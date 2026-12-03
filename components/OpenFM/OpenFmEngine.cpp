#include "OpenFmEngine.hpp"
#include "OpenFmMetadata.h"

#include <algorithm>
#include <atomic>
#include <cstdlib>
#include <exception>
#include <cstdio>
#include <mutex>
#include <cstring>
#include <string>
#include <vector>

#include "board.h"
#include "esp_audio_dec_default.h"
#include "esp_audio_simple_dec_default.h"
#include "esp_crt_bundle.h"
#include "esp_http_client.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/queue.h"
#include "cJSON.h"

#include "impl/esp_ts_dec.h"

namespace openfm_engine {
namespace {
constexpr char TAG[] = "OpenFM_ENGINE";
constexpr char STREAM_BASE[] = "https://stream-cdn-1.open.fm";
constexpr size_t MAX_PLAYLIST = 32 * 1024;
constexpr size_t MAX_SEGMENT = 512 * 1024;
constexpr size_t OUT_BUFFER_SIZE = 16 * 1024;

std::atomic<bool> s_running{false};
std::atomic<bool> s_stop{false};
std::atomic<State> s_state{State::STOPPED};
std::atomic<uint32_t> s_ts_kbps{0};
// Sample rate and PCM bits are published together in one 32-bit atomic.
std::atomic<uint32_t> s_pcm_format{0};
std::once_flag s_decoder_registration_once;
esp_audio_err_t s_decoder_registration_result = ESP_AUDIO_ERR_FAIL;

struct HttpBody {
    std::string data;
    size_t limit;
    uint8_t *direct = nullptr;
    size_t used = 0;
    bool overflow = false;
};

esp_err_t http_event(esp_http_client_event_t *event)
{
    if (s_stop.load()) return ESP_FAIL;
    if (event->event_id == HTTP_EVENT_ON_DATA && event->user_data && event->data && event->data_len > 0) {
        auto *body = static_cast<HttpBody *>(event->user_data);
        const size_t n = static_cast<size_t>(event->data_len);
        if (body->overflow || n > body->limit - body->used) {
            body->overflow = true;
            return ESP_FAIL;
        }
        if (body->direct) memcpy(body->direct + body->used, event->data, n);
        else {
            try { body->data.append(static_cast<const char *>(event->data), n); }
            catch (...) { body->overflow = true; return ESP_ERR_NO_MEM; }
        }
        body->used += n;
    }
    return ESP_OK;
}

bool http_request(const std::string &url, HttpBody &context, int *http_status = nullptr)
{
    esp_http_client_config_t config{};
    config.url = url.c_str();
    config.timeout_ms = 12000;
    config.buffer_size = 4096;
    config.buffer_size_tx = 2048;
    config.event_handler = http_event;
    config.user_data = &context;
    config.crt_bundle_attach = esp_crt_bundle_attach;
    config.keep_alive_enable = true;
    esp_http_client_handle_t client = esp_http_client_init(&config);
    if (!client) return false;

    esp_http_client_set_header(client, "User-Agent", "OpenFM-ESP32P4/0.3");
    esp_http_client_set_header(client, "Accept", "*/*");
    esp_err_t err = esp_http_client_perform(client);
    int status = esp_http_client_get_status_code(client);
    esp_http_client_cleanup(client);
    if (http_status) *http_status = status;
    if (s_stop.load()) return false;
    if (context.overflow || err != ESP_OK || (status != 200 && status != 206)) {
        ESP_LOGW(TAG, "HTTP request failed: err=%s status=%d", esp_err_to_name(err), status);
        return false;
    }
    return context.used != 0;
}

bool http_get(const std::string &url, std::string &body, size_t limit)
{
    HttpBody context{{}, limit};
    if (!http_request(url, context)) return false;
    body.swap(context.data);
    return true;
}


std::string url_encode(const std::string &input)
{
    static constexpr char HEX[] = "0123456789ABCDEF";
    std::string out;
    for (unsigned char c : input) {
        if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
            (c >= '0' && c <= '9') || c == '-' || c == '_' || c == '.' || c == '~') {
            out.push_back(static_cast<char>(c));
        } else {
            out.push_back('%');
            out.push_back(HEX[c >> 4]);
            out.push_back(HEX[c & 0x0F]);
        }
    }
    return out;
}

bool resolve_channel(uint16_t channel, std::string &playlist_url)
{
    char id[20];
    snprintf(id, sizeof(id), "OFM%u", static_cast<unsigned>(channel));
    const std::string source = std::string(STREAM_BASE) + "/" + id + "/ngrp:standard/playlist.m3u8";
    const std::string api = "https://open.fm/api/user/token?fp=" + url_encode(source);
    std::string json;
    if (!http_get(api, json, 16 * 1024)) return false;

    cJSON *root = cJSON_ParseWithLength(json.data(), json.size());
    if (!root) return false;
    const cJSON *url = cJSON_GetObjectItemCaseSensitive(root, "url");
    bool ok = cJSON_IsString(url) && url->valuestring &&
              (strncmp(url->valuestring, "https://", 8) == 0 || strncmp(url->valuestring, "http://", 7) == 0);
    if (ok) playlist_url.assign(url->valuestring);
    cJSON_Delete(root);
    if (ok) ESP_LOGI(TAG, "OpenFM token URL received (%u chars)", static_cast<unsigned>(playlist_url.size()));
    return ok;
}

std::string trim(std::string value)
{
    const auto first = value.find_first_not_of(" \r\n\t");
    if (first == std::string::npos) return {};
    const auto last = value.find_last_not_of(" \r\n\t");
    return value.substr(first, last - first + 1);
}

std::string resolve_uri(const std::string &base, const std::string &child)
{
    if (child.rfind("https://", 0) == 0 || child.rfind("http://", 0) == 0) return child;
    const size_t scheme = base.find("://");
    if (scheme == std::string::npos) return {};
    const size_t host_end = base.find('/', scheme + 3);
    const std::string origin = host_end == std::string::npos ? base : base.substr(0, host_end);
    if (child.rfind("//", 0) == 0) return base.substr(0, scheme + 1) + child;
    std::string clean_base = base;
    std::string inherited_query;
    const size_t query = clean_base.find('?');
    if (query != std::string::npos) {
        inherited_query = clean_base.substr(query);
        clean_base.resize(query);
    }
    if (!child.empty() && child[0] == '/') {
        std::string resolved = origin + child;
        if (!inherited_query.empty() && resolved.find('?') == std::string::npos) resolved += inherited_query;
        return resolved;
    }
    const size_t slash = clean_base.rfind('/');
    if (slash == std::string::npos) return {};
    std::string resolved = clean_base.substr(0, slash + 1) + child;
    if (!inherited_query.empty() && resolved.find('?') == std::string::npos) resolved += inherited_query;
    return resolved;
}

bool get_media_url(const std::string &master_url, std::string &media_url)
{
    std::string playlist;
    if (!http_get(master_url, playlist, MAX_PLAYLIST)) return false;
    size_t pos = 0;
    bool next_is_variant = false;
    while (pos < playlist.size()) {
        const size_t end = playlist.find('\n', pos);
        std::string line = trim(playlist.substr(pos, end == std::string::npos ? std::string::npos : end - pos));
        pos = end == std::string::npos ? playlist.size() : end + 1;
        if (line.rfind("#EXT-X-STREAM-INF:", 0) == 0) {
            next_is_variant = true;
        } else if (next_is_variant && !line.empty() && line[0] != '#') {
            media_url = resolve_uri(master_url, line);
            return !media_url.empty();
        }
    }
    // OpenFM may return a media playlist directly.
    if (playlist.rfind("#EXTM3U", 0) == 0 && playlist.find("#EXTINF:") != std::string::npos) {
        media_url = master_url;
        return true;
    }
    return false;
}

struct MediaPlaylist {
    int64_t sequence = 0;
    bool end = false;
    std::vector<std::string> segments;
    std::vector<uint32_t> duration_ms;
};

bool parse_media(const std::string &url, const std::string &text, MediaPlaylist &out)
{
    if (text.find("#EXT-X-KEY:") != std::string::npos || text.find("#EXT-X-MAP:") != std::string::npos) {
        ESP_LOGE(TAG, "Encrypted HLS or fMP4 playlist is not supported by this first player build");
        return false;
    }
    size_t pos = 0;
    uint32_t duration_ms = 0;
    while (pos < text.size()) {
        const size_t end = text.find('\n', pos);
        std::string line = trim(text.substr(pos, end == std::string::npos ? std::string::npos : end - pos));
        pos = end == std::string::npos ? text.size() : end + 1;
        if (line.rfind("#EXT-X-MEDIA-SEQUENCE:", 0) == 0) {
            out.sequence = strtoll(line.c_str() + 22, nullptr, 10);
        } else if (line.rfind("#EXTINF:", 0) == 0) {
            const double seconds = strtod(line.c_str() + 8, nullptr);
            duration_ms = (seconds >= 0.001 && seconds <= 3600.0)
                ? static_cast<uint32_t>(seconds * 1000.0 + 0.5) : 0;
        } else if (line == "#EXT-X-ENDLIST") {
            out.end = true;
        } else if (!line.empty() && line[0] != '#') {
            const std::string full = resolve_uri(url, line);
            if (!full.empty() && out.segments.size() < 16) {
                out.segments.push_back(full);
                out.duration_ms.push_back(duration_ms);
            }
            duration_ms = 0;
        }
    }
    return !out.segments.empty();
}

bool write_pcm(const uint8_t *pcm, uint32_t bytes, esp_audio_simple_dec_handle_t decoder,
               uint32_t &active_rate, uint8_t &active_bits, uint8_t &active_channels)
{
    esp_audio_simple_dec_info_t info{};
    if (esp_audio_simple_dec_get_info(decoder, &info) != ESP_AUDIO_ERR_OK) return false;
    if (info.sample_rate == 0 || info.channel == 0 || info.channel > 2 ||
        (info.bits_per_sample != 16 && info.bits_per_sample != 32)) {
        ESP_LOGE(TAG, "Unsupported PCM format: %lu Hz, %u bit, %u ch",
                 static_cast<unsigned long>(info.sample_rate), info.bits_per_sample, info.channel);
        return false;
    }
    if (info.sample_rate != active_rate || info.bits_per_sample != active_bits || info.channel != active_channels) {
        const i2s_slot_mode_t mode = info.channel == 1 ? I2S_SLOT_MODE_MONO : I2S_SLOT_MODE_STEREO;
        esp_err_t err = board_codec_set_fs(info.sample_rate, info.bits_per_sample, mode);
        if (err != ESP_OK) {
            ESP_LOGE(TAG, "ES8311 clock setup failed: %s", esp_err_to_name(err));
            return false;
        }
        active_rate = info.sample_rate;
        active_bits = info.bits_per_sample;
        active_channels = info.channel;
        s_pcm_format.store((active_rate << 8) | active_bits);
        ESP_LOGI(TAG, "PCM output: %lu Hz, %u bit, %u ch", static_cast<unsigned long>(active_rate), active_bits, active_channels);
    }
    size_t offset = 0;
    while (offset < bytes && !s_stop.load()) {
        size_t written = 0;
        if (board_i2s_write(const_cast<uint8_t *>(pcm + offset), bytes - offset,
                            &written, 1000) != ESP_OK || !written || written > bytes - offset) return false;
        offset += written;
    }
    return offset == bytes;
}

bool decode_segment(esp_audio_simple_dec_handle_t decoder, uint8_t *data, size_t data_size,
                    uint32_t &active_rate, uint8_t &active_bits, uint8_t &active_channels)
{
    if (data_size < 188 || data[0] != 0x47) {
        ESP_LOGW(TAG, "Segment is not MPEG-TS or is too short");
        return false;
    }

    uint8_t *out_buffer = static_cast<uint8_t *>(heap_caps_malloc(OUT_BUFFER_SIZE, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    if (!out_buffer) out_buffer = static_cast<uint8_t *>(malloc(OUT_BUFFER_SIZE));
    if (!out_buffer) return false;

    bool ok = true;
    esp_audio_simple_dec_raw_t raw{};
    raw.buffer = data;
    raw.len = static_cast<uint32_t>(data_size);
    esp_audio_simple_dec_out_t out{};
    out.buffer = out_buffer;
    out.len = OUT_BUFFER_SIZE;
    unsigned no_progress = 0;
    while (raw.len && !s_stop.load()) {
        raw.consumed = 0;
        out.decoded_size = 0;
        out.needed_size = 0;
        const esp_audio_err_t ret = esp_audio_simple_dec_process(decoder, &raw, &out);
        if (ret == ESP_AUDIO_ERR_BUFF_NOT_ENOUGH) {
            if (out.needed_size <= out.len || out.needed_size > 256 * 1024) { ok = false; break; }
            uint8_t *larger = static_cast<uint8_t *>(heap_caps_realloc(out_buffer, out.needed_size, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
            if (!larger) { ok = false; break; }
            out_buffer = larger;
            out.buffer = out_buffer;
            out.len = out.needed_size;
            continue;
        }
        if (ret != ESP_AUDIO_ERR_OK) {
            ESP_LOGE(TAG, "MPEG-TS/AAC decode error: %d", static_cast<int>(ret));
            ok = false;
            break;
        }
        if (raw.consumed > raw.len) { ok = false; break; }
        if (raw.consumed) OpenFmMetadata::feed(raw.buffer, raw.consumed);
        if (out.decoded_size && !write_pcm(out.buffer, out.decoded_size, decoder,
                                           active_rate, active_bits, active_channels)) {
            ok = false;
            break;
        }
        if (raw.consumed == 0) {
            if (out.decoded_size == 0 || ++no_progress > 32) {
                ESP_LOGW(TAG, "Decoder needs more input; segment ended with unconsumed bytes");
                ok = false;
                break;
            }
        } else {
            no_progress = 0;
            raw.buffer += raw.consumed;
            raw.len -= raw.consumed;
        }
        out.decoded_size = 0;
        out.needed_size = 0;
    }
    free(out_buffer);
    return ok && !s_stop.load();
}

// Only the network task owns HTTP; only the audio task owns the decoder and I2S.
constexpr UBaseType_t QUEUE_DEPTH = 4;
constexpr UBaseType_t PREBUFFER = 3;
struct Segment { uint8_t *data; size_t size; int64_t sequence; uint32_t duration_ms; };
struct NetworkContext {
    QueueHandle_t queue;
    uint16_t channel;
    std::atomic<bool> done{false};
    std::atomic<bool> cancel{false};
};
std::atomic<unsigned> s_buffered{0};
std::atomic<unsigned> s_rebuffers{0};

void network_loop(NetworkContext &ctx)
{
    int64_t last = -1;
    unsigned failures = 0;
    std::string media_url;
    while (!s_stop.load() && !ctx.cancel.load()) {
        if (uxQueueSpacesAvailable(ctx.queue) == 0) {
            vTaskDelay(pdMS_TO_TICKS(80));
            continue;
        }
        if (media_url.empty()) {
            std::string master;
            if (!resolve_channel(ctx.channel, master) || !get_media_url(master, media_url)) {
                media_url.clear();
                if (++failures >= 8) return;
                vTaskDelay(pdMS_TO_TICKS(700));
                continue;
            }
        }
        std::string text;
        MediaPlaylist list;
        if (!http_get(media_url, text, MAX_PLAYLIST) || !parse_media(media_url, text, list)) {
            media_url.clear();
            if (++failures >= 8) return;
            vTaskDelay(pdMS_TO_TICKS(700));
            continue;
        }
        size_t first = last < 0 && list.segments.size() > PREBUFFER ? list.segments.size() - PREBUFFER : 0;
        bool failed = false;
        bool deferred = false;
        for (size_t i = first; i < list.segments.size() && (!s_stop.load() && !ctx.cancel.load()); ++i) {
            const int64_t seq = list.sequence + static_cast<int64_t>(i);
            if (seq <= last) continue;
            // Avoid requesting a segment while the queue is full.
            if (uxQueueSpacesAvailable(ctx.queue) == 0) {
                while (uxQueueSpacesAvailable(ctx.queue) == 0 && !s_stop.load() && !ctx.cancel.load()) {
                    vTaskDelay(pdMS_TO_TICKS(40));
                }
                deferred = true;
                break; // Refresh playlist when the buffer has space again.
            }
            if (s_stop.load() || ctx.cancel.load()) break;
            // The response body goes directly into PSRAM. No second large heap copy.
            Segment seg{static_cast<uint8_t *>(heap_caps_malloc(MAX_SEGMENT, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT)), 0, seq, list.duration_ms[i]};
            if (!seg.data) { ESP_LOGE(TAG, "PSRAM segment allocation failed"); return; }
            HttpBody body{{}, MAX_SEGMENT, seg.data};
            int http_status = 0;
            const TickType_t download_started = xTaskGetTickCount();
            if (!http_request(list.segments[i], body, &http_status) || body.used < 188 || seg.data[0] != 0x47) {
                free(seg.data);
                if (s_stop.load() || ctx.cancel.load()) return;
                ESP_LOGW(TAG, "Segment %lld unavailable (HTTP %d); refreshing live playlist", static_cast<long long>(seq), http_status);
                // Expired segments must not be retried forever. Retry other failures via a fresh playlist.
                if (http_status == 404 || http_status == 410) last = seq;
                failed = true;
                break;
            }
            seg.size = body.used;
            const unsigned download_ms = static_cast<unsigned>((xTaskGetTickCount() - download_started) * portTICK_PERIOD_MS);
            bool sent = false;
            while ((!s_stop.load() && !ctx.cancel.load())) {
                if (xQueueSend(ctx.queue, &seg, pdMS_TO_TICKS(100)) == pdTRUE) { sent = true; break; }
            }
            if (!sent) { free(seg.data); return; }
            last = seq;
            failures = 0;
            s_buffered.store(uxQueueMessagesWaiting(ctx.queue));
            ESP_LOGI(TAG, "HLS queued %lld, buffered=%u/%u, download=%u ms", static_cast<long long>(seq), s_buffered.load(), static_cast<unsigned>(QUEUE_DEPTH), download_ms);
        }
        if (failed && ++failures >= 4) { media_url.clear(); if (failures >= 8) return; }
        if (list.end && !failed && !deferred) return;
        if ((!s_stop.load() && !ctx.cancel.load())) vTaskDelay(pdMS_TO_TICKS(failed ? 250 : 400));
    }
}

void network_task(void *arg)
{
    auto *ctx = static_cast<NetworkContext *>(arg);
    try {
        network_loop(*ctx);
    } catch (const std::exception &e) {
        ESP_LOGE(TAG, "Network task exception: %s", e.what());
    } catch (...) {
        ESP_LOGE(TAG, "Network task exception");
    }
    ctx->done.store(true); // No further accesses to ctx after publishing done.
    vTaskDelete(nullptr);
}

void worker(void *arg)
{
    const uint16_t channel = *static_cast<uint16_t *>(arg);
    free(arg);
    s_state.store(State::CONNECTING);
    ESP_LOGI(TAG, "Starting channel OFM%u", static_cast<unsigned>(channel));

    esp_audio_simple_dec_handle_t decoder = nullptr;
    bool codec_ready = false;
    uint32_t active_rate = 0;
    uint8_t active_bits = 0, active_channels = 0;

    do {
        if (board_codec_init() != ESP_OK) {
            ESP_LOGE(TAG, "Board codec initialization failed");
            break;
        }
        codec_ready = true;
        if (board_codec_dev_resume() != ESP_OK) {
            ESP_LOGE(TAG, "Board codec resume failed");
            break;
        }
        std::call_once(s_decoder_registration_once, []() {
            s_decoder_registration_result = esp_audio_dec_register_default();
            if (s_decoder_registration_result == ESP_AUDIO_ERR_OK) {
                s_decoder_registration_result = esp_audio_simple_dec_register_default();
            }
        });
        if (s_decoder_registration_result != ESP_AUDIO_ERR_OK) {
            ESP_LOGE(TAG, "Espressif audio decoder registration failed: %d", static_cast<int>(s_decoder_registration_result));
            break;
        }
        esp_ts_dec_cfg_t ts_cfg{};
        ts_cfg.aac_plus_enable = true;
        esp_audio_simple_dec_cfg_t dec_cfg{};
        dec_cfg.dec_type = ESP_AUDIO_SIMPLE_DEC_TYPE_TS;
        dec_cfg.dec_cfg = &ts_cfg;
        dec_cfg.cfg_size = sizeof(ts_cfg);
        dec_cfg.use_frame_dec = false;
        if (esp_audio_simple_dec_open(&dec_cfg, &decoder) != ESP_AUDIO_ERR_OK || !decoder) {
            ESP_LOGE(TAG, "Could not open MPEG-TS decoder; check CONFIG_AUDIO_SIMPLE_DEC_TS_SUPPORT and AAC support");
            break;
        }
        QueueHandle_t queue = xQueueCreate(QUEUE_DEPTH, sizeof(Segment));
        if (!queue) break;
        NetworkContext ctx{queue, channel};
        s_buffered.store(0);
        s_rebuffers.store(0);
        if (xTaskCreate(network_task, "openfm_net", 16384, &ctx, 4, nullptr) != pdPASS) {
            vQueueDelete(queue);
            break;
        }
        bool buffering = true;
        bool played = false;
        bool decode_failed = false;
        int64_t previous = -1;
        uint32_t underruns = board_i2s_get_tx_underrun_count();
        while (!s_stop.load()) {
            const auto count = uxQueueMessagesWaiting(queue);
            s_buffered.store(count);
            if (buffering && count < PREBUFFER && !ctx.done.load()) {
                vTaskDelay(pdMS_TO_TICKS(40));
                continue;
            }
            Segment seg{};
            if (xQueueReceive(queue, &seg, pdMS_TO_TICKS(100)) != pdTRUE) {
                if (ctx.done.load()) break;
                if (!buffering) {
                    buffering = true;
                    if (played) ++s_rebuffers;
                    s_state.store(State::CONNECTING);
                    ESP_LOGW(TAG, "HLS rebuffer #%u", s_rebuffers.load());
                }
                continue;
            }
            if (buffering) {
                buffering = false;
                underruns = board_i2s_get_tx_underrun_count();
                s_state.store(State::PLAYING);
                ESP_LOGI(TAG, "HLS playback start, buffered=%u", static_cast<unsigned>(count));
            }
            s_buffered.store(uxQueueMessagesWaiting(queue));
            if (previous >= 0 && seg.sequence != previous + 1) {
                ESP_LOGW(TAG, "HLS sequence discontinuity");
                OpenFmMetadata::reset();
                esp_audio_simple_dec_close(decoder);
                decoder = nullptr;
                if (esp_audio_simple_dec_open(&dec_cfg, &decoder) != ESP_AUDIO_ERR_OK || !decoder) {
                    free(seg.data); decode_failed = true; break;
                }
            }
            // Match ESP32-S3: full MPEG-TS bytes divided by EXTINF duration.
            // Publish at consumption time, not when a future segment is downloaded.
            s_ts_kbps.store(seg.duration_ms >= 500
                ? static_cast<uint32_t>(static_cast<uint64_t>(seg.size) * 8ULL / seg.duration_ms) : 0);
            const bool ok = decode_segment(decoder, seg.data, seg.size, active_rate, active_bits, active_channels);
            previous = seg.sequence;
            free(seg.data);
            if (!ok) { if (!s_stop.load()) decode_failed = true; break; }
            played = true;
            s_buffered.store(uxQueueMessagesWaiting(queue));
            const uint32_t now = board_i2s_get_tx_underrun_count();
            ESP_LOGI(TAG, "Played HLS segment %lld; queue=%u; rebuffer=%u; DMA underrun delta=%lu",
                     static_cast<long long>(previous), s_buffered.load(), s_rebuffers.load(), static_cast<unsigned long>(now - underruns));
            underruns = now;
        }
        // Stop producer and wait until it has released all local objects before freeing queue.
        ctx.cancel.store(true);
        while (!ctx.done.load()) vTaskDelay(pdMS_TO_TICKS(50));
        Segment leftover{};
        while (xQueueReceive(queue, &leftover, 0) == pdTRUE) free(leftover.data);
        vQueueDelete(queue);
        s_buffered.store(0);
        if (decode_failed) ESP_LOGE(TAG, "Audio decoding stopped after error");
    } while (false);

    s_state.store(State::STOPPING);
    if (decoder) esp_audio_simple_dec_close(decoder);
    if (codec_ready) (void)board_codec_output_stop();
    s_state.store(s_stop.load() ? State::STOPPED : State::ERROR);
    s_running.store(false);
    ESP_LOGI(TAG, "OpenFM worker finished (state=%d)", static_cast<int>(s_state.load()));
    vTaskDelete(nullptr);
}
} // namespace

bool start(uint16_t channel_id)
{
    if (channel_id == 0 || s_running.exchange(true)) return false;
    s_stop.store(false);
    s_state.store(State::CONNECTING);
    s_buffered.store(0);
    s_rebuffers.store(0);
    s_ts_kbps.store(0);
    s_pcm_format.store(0);
    OpenFmMetadata::reset();
    auto *arg = static_cast<uint16_t *>(malloc(sizeof(uint16_t)));
    if (!arg) { s_state.store(State::ERROR); s_running.store(false); return false; }
    *arg = channel_id;
    if (xTaskCreate(worker, "openfm_hls", 24576, arg, 5, nullptr) != pdPASS) {
        free(arg);
        s_state.store(State::ERROR);
        s_running.store(false);
        return false;
    }
    return true;
}

void stop()
{
    if (s_running.load()) {
        s_stop.store(true);
        s_state.store(State::STOPPING);
    }
}

bool is_running() { return s_running.load(); }
State state() { return s_state.load(); }
unsigned buffered_segments() { return s_buffered.load(); }
unsigned rebuffer_count() { return s_rebuffers.load(); }
AudioInfo audio_info()
{
    const uint32_t pcm = s_pcm_format.load();
    return {s_ts_kbps.load(), pcm >> 8, static_cast<uint8_t>(pcm & 0xff)};
}

const char *state_text()
{
    switch (state()) {
    case State::CONNECTING: return "Laczenie / buforowanie HLS...";
    case State::PLAYING: return "Odtwarzanie HLS/AAC";
    case State::STOPPING: return "Zatrzymywanie...";
    case State::ERROR: return "Blad odtwarzania - sprawdz log UART";
    default: return "Zatrzymano";
    }
}

} // namespace openfm_engine
