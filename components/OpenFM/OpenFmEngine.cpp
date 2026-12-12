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
#include "driver/i2s_std.h"
#include "driver/gpio.h"
#include "driver/rtc_io.h"
#include "driver/pulse_cnt.h"
#include "esp_timer.h"
#include "esp_attr.h"
#include "esp_audio_dec_default.h"
#include "esp_audio_simple_dec_default.h"
#include "esp_crt_bundle.h"
#include "esp_http_client.h"
#include "esp_heap_caps.h"
#include "esp_wifi.h"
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
std::atomic<bool> s_muted{false};
std::atomic<bool> s_stop{false};
std::atomic<State> s_state{State::STOPPED};
std::atomic<uint32_t> s_ts_kbps{0};
std::mutex s_segment_mutex;
std::mutex s_diag_mutex;
Diagnostics s_diag{};
std::mutex s_level_mutex;
LevelWindow s_level_window;
LevelInfo s_levels{};
void reset_levels(uint32_t rate=0) {
    s_level_window.reset(rate);
    std::lock_guard<std::mutex> g(s_level_mutex);s_levels=LevelInfo{};
}
void publish_levels(const uint32_t peaks[2], bool window_changed) {
    const auto window=window_changed?s_level_window.snapshot():LevelInfo{};
    std::lock_guard<std::mutex> g(s_level_mutex);
    if(window_changed)s_levels.frames=window.frames;
    for(unsigned c=0;c<2;++c){if(window_changed){s_levels.rms[c]=window.rms[c];s_levels.window_peak[c]=window.window_peak[c];}s_levels.peak[c]=std::max(s_levels.peak[c],peaks[c]);}
}
void log_levels() {
    LevelInfo v;
    {std::lock_guard<std::mutex> g(s_level_mutex);v=s_levels;}
    if(!v.frames)return;
    char rms[2][24],peak[2][24],crest[2][24];
    for(unsigned c=0;c<2;++c){
        if(v.rms[c])snprintf(rms[c],sizeof(rms[c]),"%.2f",level_dbfs(v.rms[c]));else snprintf(rms[c],sizeof(rms[c]),"-inf");
        if(v.window_peak[c])snprintf(peak[c],sizeof(peak[c]),"%.2f",level_dbfs(v.window_peak[c]));else snprintf(peak[c],sizeof(peak[c]),"-inf");
        if(v.rms[c]&&v.window_peak[c])snprintf(crest[c],sizeof(crest[c]),"%.2f",level_dbfs(v.window_peak[c])-level_dbfs(v.rms[c]));else snprintf(crest[c],sizeof(crest[c]),"--");
    }
    ESP_LOGI(TAG,"[LEVEL] RMS150 dBFS L=%s R=%s | PEAK150 dBFS L=%s R=%s | CREST dB L=%s R=%s | frames=%lu",rms[0],rms[1],peak[0],peak[1],crest[0],crest[1],(unsigned long)v.frames);
}
void sample_queue(unsigned n) {
    std::lock_guard<std::mutex> g(s_diag_mutex);
    if(s_diag.first_pcm_us) {s_diag.queue_min=std::min<uint32_t>(s_diag.queue_min,n); ++s_diag.queue_samples; s_diag.queue_sum+=n;}
}
void account_queue(uint32_t duration,bool add) {
    std::lock_guard<std::mutex> g(s_diag_mutex);
    if(add)++s_diag.queue_count;else if(s_diag.queue_count)--s_diag.queue_count;
    if(duration) {if(add)s_diag.queue_ms+=duration;else s_diag.queue_ms-=std::min(s_diag.queue_ms,duration);}
    else {if(add)++s_diag.queue_unknown;else if(s_diag.queue_unknown)--s_diag.queue_unknown;}
}
SegmentInfo s_segment_info{0, 0, -1};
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
    struct HttpActivity {
        HttpActivity(){std::lock_guard<std::mutex> g(s_diag_mutex);s_diag.http_busy=true;}
        ~HttpActivity(){std::lock_guard<std::mutex> g(s_diag_mutex);s_diag.http_busy=false;}
    } activity;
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
    if (!client) {
        std::lock_guard<std::mutex> g(s_diag_mutex); ++s_diag.errors;
        if(http_status){s_diag.http_status=0;s_diag.tls_known=false;}return false;
    }

    esp_http_client_set_header(client, "User-Agent", "OpenFM-ESP32P4/0.3");
    esp_http_client_set_header(client, "Accept", "*/*");
    esp_err_t err = esp_http_client_perform(client);
    int status = esp_http_client_get_status_code(client);
    esp_http_client_cleanup(client);
    if (http_status) *http_status = status;
    if(!s_stop.load()) {
        std::lock_guard<std::mutex> g(s_diag_mutex);
        if(http_status){
            s_diag.http_status=status>0?static_cast<uint32_t>(status):0;
            s_diag.tls_known=url.compare(0,8,"https://")==0 && status>0;
            s_diag.tls_ok=s_diag.tls_known;
        }
        if(context.overflow || err!=ESP_OK || (status!=200 && status!=206) || !context.used) ++s_diag.errors;
    }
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

// V0.6 test: independent TX peripheral, no changes to the onboard codec bus.
// V0.6g: P3 GPIO2 BCK, GPIO3 WS, GPIO4 DATA; SCK grounded.
i2s_chan_handle_t dac_tx = nullptr;
bool dac_enabled = false;
static uint32_t dac_underruns = 0;
static int32_t dac_gain = 0;
static uint32_t dac_diag_frames = 0;
static uint32_t dac_diag_peak = 0;
static int64_t dac_tx_report_us=0;
// PCNT reads back the pad input path; it is not an analog measurement.
struct PadCounter {
    gpio_num_t pin;
    pcnt_unit_handle_t unit = nullptr;
    pcnt_channel_handle_t chan = nullptr;
    bool enabled = false;
    bool started = false;
};
static PadCounter pad_counts[] = {{GPIO_NUM_2}, {GPIO_NUM_3}, {GPIO_NUM_4}};
static int64_t pad_epoch_us = 0;
static void pad_counter_close(PadCounter &p)
{
    if (p.started) (void)pcnt_unit_stop(p.unit);
    if (p.enabled) (void)pcnt_unit_disable(p.unit);
    if (p.chan) (void)pcnt_del_channel(p.chan);
    if (p.unit) (void)pcnt_del_unit(p.unit);
    p.unit = nullptr; p.chan = nullptr; p.enabled = false; p.started = false;
}
static esp_err_t pad_counter_open(PadCounter &p)
{
    pcnt_unit_config_t u{};
    u.low_limit = -30000; u.high_limit = 30000;
    u.flags.accum_count = 1;
    esp_err_t e = pcnt_new_unit(&u, &p.unit);
    if (e == ESP_OK) {
        pcnt_chan_config_t c{};
        c.edge_gpio_num = p.pin; c.level_gpio_num = -1;
        e = pcnt_new_channel(p.unit, &c, &p.chan);
    }
    if (e == ESP_OK) e = pcnt_channel_set_edge_action(p.chan, PCNT_CHANNEL_EDGE_ACTION_INCREASE, PCNT_CHANNEL_EDGE_ACTION_HOLD);
    if (e == ESP_OK) e = pcnt_unit_add_watch_point(p.unit, u.high_limit);
    if (e == ESP_OK) e = pcnt_unit_add_watch_point(p.unit, u.low_limit);
    if (e == ESP_OK) { e = pcnt_unit_enable(p.unit); p.enabled = (e == ESP_OK); }
    if (e != ESP_OK) pad_counter_close(p);
    return e;
}
static void pad_report()
{
    const int64_t now = esp_timer_get_time();
    const int64_t elapsed = now - pad_epoch_us;
    if (elapsed < 1000000) return;
    for (auto &p : pad_counts) {
        if (!p.started) continue;
        int count = 0;
        esp_err_t e = pcnt_unit_get_count(p.unit, &count);
        if (e == ESP_OK) {
            ESP_LOGI(TAG, "PCNT GPIO%d: edges=%d window=%lld us rate=%lld Hz", (int)p.pin, count,
                     (long long)elapsed, (long long)((int64_t)count * 1000000 / elapsed));
            {
                std::lock_guard<std::mutex> g(s_diag_mutex);
                const uint32_t hz=static_cast<uint32_t>(std::max<int64_t>(0,(int64_t)count*1000000/elapsed));
                if(p.pin==GPIO_NUM_2){s_diag.bck_hz=hz;s_diag.bck_valid=true;}
                else if(p.pin==GPIO_NUM_3){s_diag.lrck_hz=hz;s_diag.lrck_valid=true;}
                else if(p.pin==GPIO_NUM_4){s_diag.din_edges=hz;s_diag.din_valid=true;}
            }
            (void)pcnt_unit_clear_count(p.unit);
        } else ESP_LOGW(TAG, "PCNT GPIO%d read: %s", (int)p.pin, esp_err_to_name(e));
    }
    pad_epoch_us = esp_timer_get_time();
}
static esp_err_t prepare_pad(gpio_num_t pin)
{
    esp_err_t e = rtc_gpio_hold_dis(pin);
    if (e == ESP_OK) e = rtc_gpio_deinit(pin);
    if (e == ESP_OK) e = gpio_hold_dis(pin);
    if (e == ESP_OK) e = gpio_reset_pin(pin);
    if (e == ESP_OK) e = gpio_sleep_sel_dis(pin);
    ESP_LOGI(TAG, "GPIO%d prepare HP/HOLD/sleep: %s", (int)pin, esp_err_to_name(e));
    return e;
}
static bool IRAM_ATTR dac_overflow(i2s_chan_handle_t, i2s_event_data_t *, void *)
{
    __atomic_fetch_add(&dac_underruns, 1U, __ATOMIC_RELAXED);
    return false;
}
void dac_close()
{
    reset_levels();
    for (auto &p : pad_counts) pad_counter_close(p);
    if (!dac_tx) return;
    if (dac_enabled) (void)i2s_channel_disable(dac_tx);
    (void)i2s_del_channel(dac_tx);
    dac_tx = nullptr;
    dac_enabled = false;
    (void)gpio_reset_pin(GPIO_NUM_2);
    (void)gpio_reset_pin(GPIO_NUM_3);
    (void)gpio_reset_pin(GPIO_NUM_4);
    dac_gain = 0;
    dac_diag_frames = 0;
    dac_diag_peak = 0;
    {std::lock_guard<std::mutex> g(s_diag_mutex);s_diag.bck_valid=s_diag.lrck_valid=s_diag.din_valid=false;s_diag.tx_bps=0;}
}

esp_err_t dac_open(uint32_t rate)
{
    dac_close();
    // Set up input routes BEFORE I2S config, to avoid PCNT taking over outputs.
    for (auto &p : pad_counts) {
        esp_err_t e = prepare_pad(p.pin);
        if (e != ESP_OK) { dac_close(); return e; }
        e = pad_counter_open(p);
        if (e != ESP_OK) ESP_LOGW(TAG, "PCNT GPIO%d unavailable: %s", (int)p.pin, esp_err_to_name(e));
    }
    // Explicit I2S0 TX; onboard audio remains on I2S1.
    i2s_chan_config_t chan = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_0, I2S_ROLE_MASTER);
    chan.dma_desc_num = 8;
    chan.dma_frame_num = 256;
    chan.auto_clear = true;
    esp_err_t err = i2s_new_channel(&chan, &dac_tx, nullptr);
    if (err != ESP_OK) { dac_close(); return err; }
    i2s_std_config_t cfg{};
    cfg.clk_cfg = I2S_STD_CLK_DEFAULT_CONFIG(rate);
    cfg.clk_cfg.mclk_multiple = I2S_MCLK_MULTIPLE_256;
    cfg.slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_STEREO);
    cfg.gpio_cfg.mclk = I2S_GPIO_UNUSED;
    cfg.gpio_cfg.bclk = GPIO_NUM_2;
    cfg.gpio_cfg.ws = GPIO_NUM_3;
    cfg.gpio_cfg.dout = GPIO_NUM_4;
    cfg.gpio_cfg.din = I2S_GPIO_UNUSED;
    err = i2s_channel_init_std_mode(dac_tx, &cfg);
    if (err == ESP_OK) {
        i2s_event_callbacks_t cb{};
        cb.on_send_q_ovf = dac_overflow;
        err = i2s_channel_register_event_callback(dac_tx, &cb, nullptr);
    }
    if (err == ESP_OK) {
        const gpio_num_t pins[] = {GPIO_NUM_2, GPIO_NUM_3, GPIO_NUM_4};
        for (auto pin : pins) {
            err = gpio_set_drive_capability(pin, GPIO_DRIVE_CAP_3);
            if (err == ESP_OK) err = gpio_sleep_sel_dis(pin);
            if (err == ESP_OK) err = gpio_input_enable(pin);
            if (err == ESP_OK) err = gpio_set_pull_mode(pin, GPIO_FLOATING);
            if (err != ESP_OK) break;
        }
    }
    if (err == ESP_OK) err = i2s_channel_enable(dac_tx);
    if (err != ESP_OK) { dac_close(); return err; }
    dac_enabled = true;
    for (auto &p : pad_counts) {
        if (!p.enabled) continue;
        esp_err_t e = pcnt_unit_clear_count(p.unit);
        if (e == ESP_OK) e = pcnt_unit_start(p.unit);
        p.started = (e == ESP_OK);
        ESP_LOGI(TAG, "PCNT GPIO%d start: %s", (int)p.pin, esp_err_to_name(e));
    }
    pad_epoch_us = esp_timer_get_time();
    dac_tx_report_us=pad_epoch_us;
    {std::lock_guard<std::mutex> g(s_diag_mutex);s_diag.bck_valid=s_diag.lrck_valid=s_diag.din_valid=false;s_diag.tx_bps=0;}
    ESP_LOGI(TAG, "V0.6g PCM5102A: I2S0, %lu Hz, stereo 16-bit Philips, BCK=2 WS=3 DOUT=4, no MCLK", (unsigned long)rate);
    ESP_LOGI(TAG, "Expected clocks: BCK=%lu Hz LRCK=%lu Hz", (unsigned long)rate * 32UL, (unsigned long)rate);
    gpio_dump_io_configuration(stdout, (1ULL << 2) | (1ULL << 3) | (1ULL << 4));
    return ESP_OK;
}

bool write_pcm(const uint8_t *pcm, uint32_t bytes, esp_audio_simple_dec_handle_t decoder,
               uint32_t &active_rate, uint8_t &active_bits, uint8_t &active_channels)
{
    esp_audio_simple_dec_info_t info{};
    if (esp_audio_simple_dec_get_info(decoder, &info) != ESP_AUDIO_ERR_OK) return false;
    if (!info.sample_rate || !info.channel || info.channel > 2 ||
        (info.bits_per_sample != 16 && info.bits_per_sample != 32)) return false;
    const size_t sample_bytes = info.bits_per_sample / 8;
    const size_t frame_bytes = sample_bytes * info.channel;
    if (bytes % frame_bytes) return false;
    if (!dac_enabled || info.sample_rate != active_rate) {
        esp_err_t err = dac_open(info.sample_rate);
        if (err != ESP_OK) {
            {std::lock_guard<std::mutex> g(s_diag_mutex);++s_diag.i2s_errors;}
            ESP_LOGE(TAG, "PCM5102A I2S setup failed: %s", esp_err_to_name(err));
            return false;
        }
    }
    if (active_rate != info.sample_rate || active_bits != info.bits_per_sample || active_channels != info.channel) {
        reset_levels(info.sample_rate);
        active_rate = info.sample_rate;
        active_bits = info.bits_per_sample;
        active_channels = info.channel;
        s_pcm_format.store((active_rate << 8) | active_bits);
        {std::lock_guard<std::mutex> g(s_diag_mutex);s_diag.channels=active_channels;}
        ESP_LOGI(TAG, "Decoder PCM: %lu Hz, %u bit, %u ch", (unsigned long)active_rate, active_bits, active_channels);
    }
    // Scale in high precision, then quantize to signed 16-bit stereo.
    int16_t out[128 * 2];
    size_t pos = 0;
    uint32_t peaks[2]={0,0};
    uint32_t source[2]={0,0};
    while (pos < bytes && !s_stop.load()) {
        bool window_changed=false;
        const size_t frames = std::min<size_t>(128, (bytes - pos) / frame_bytes);
        const int vol = s_muted.load() ? 0 : std::max(0, std::min(100, board_codec_volume_get()));
        // Quadratic amplitude taper, Q16; 0 = mute, 100 = exact unity.
        const int32_t target = vol * vol * 65536 / 10000;
        for (size_t f = 0; f < frames; ++f) {
            // Short gain ramp prevents clicks when moving the system slider.
            if (vol == 0) dac_gain = 0;
            else if (dac_gain < target) dac_gain = std::min(target, dac_gain + 256);
            else if (dac_gain > target) dac_gain = std::max(target, dac_gain - 256);
            for (size_t ch = 0; ch < 2; ++ch) {
                const uint8_t *src = pcm + pos + f * frame_bytes + (info.channel == 1 ? 0 : ch) * sample_bytes;
                int32_t sample;
                if (sample_bytes == 2) { int16_t v; memcpy(&v, src, 2); sample = (int32_t)v * 65536; }
                else memcpy(&sample, src, 4);
                const uint32_t source_peak=static_cast<uint32_t>((sample<0?-(int64_t)sample:(int64_t)sample)>>16);
                peaks[ch]=std::max(peaks[ch],source_peak);
                source[ch]=source_peak;
                out[2*f + ch] = (int16_t)((int64_t)sample * dac_gain / 4294967296LL);
                const int64_t vout = out[2*f + ch];
                const uint32_t magnitude = (uint32_t)(vout < 0 ? -vout : vout);
                dac_diag_peak = std::max(dac_diag_peak, magnitude);
            }
            if(s_level_window.add(source[0],source[1]))window_changed=true;
        }
        size_t sent = 0;
        const size_t len = frames * 2 * sizeof(int16_t);
        while (sent < len && !s_stop.load()) {
            size_t n = 0;
            const esp_err_t err = i2s_channel_write(dac_tx, reinterpret_cast<uint8_t *>(out) + sent, len - sent, &n, 1000);
            if (err != ESP_OK || !n || n > len - sent) {
                {std::lock_guard<std::mutex> g(s_diag_mutex);++s_diag.i2s_errors;}
                ESP_LOGE(TAG, "PCM5102A write failed: %s (%u bytes)", esp_err_to_name(err), (unsigned)n);
                return false;
            }
            sent += n;
        }
        if (sent != len) return false;
        pos += frames * frame_bytes;
        dac_diag_frames += (uint32_t)frames;
        int64_t first_ms=-1;
        {std::lock_guard<std::mutex> g(s_diag_mutex);
         if(!s_diag.first_pcm_us){s_diag.first_pcm_us=esp_timer_get_time();first_ms=(s_diag.first_pcm_us-s_diag.started_us)/1000;}
         s_diag.audio_us+=static_cast<uint64_t>(frames)*1000000ULL/active_rate;}
        if(first_ms>=0)ESP_LOGI(TAG,"[FIRST PCM] start=%lld ms rate=%lu bits=%u channels=%u",(long long)first_ms,(unsigned long)active_rate,(unsigned)active_bits,(unsigned)active_channels);
        publish_levels(peaks,window_changed);peaks[0]=peaks[1]=0;
        if (dac_diag_frames >= active_rate) {
            ESP_LOGI(TAG, "PCM5102A TX: vol=%d%% peak=%lu frames=%lu", vol,
                     (unsigned long)dac_diag_peak, (unsigned long)dac_diag_frames);
            log_levels();
            pad_report();
            {
                const int64_t now=esp_timer_get_time(), dt=now-dac_tx_report_us;
                const auto stack_free=uxTaskGetStackHighWaterMark(nullptr);
                std::lock_guard<std::mutex> g(s_diag_mutex);
                s_diag.tx_bps=dt>0?static_cast<uint32_t>(static_cast<uint64_t>(dac_diag_frames)*4000000ULL/dt):0;
                s_diag.audio_stack=stack_free;
                dac_tx_report_us=now;
            }
            sample_queue(buffered_segments());
            dac_diag_frames = 0;
            dac_diag_peak = 0;
        }
    }
    return pos == bytes;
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
    bool resolved_once=false;
    int64_t next_rssi_us=0;
    while (!s_stop.load() && !ctx.cancel.load()) {
        if (uxQueueSpacesAvailable(ctx.queue) == 0) {
            const int64_t now=esp_timer_get_time();
            if(now>=next_rssi_us){
                const auto d=diagnostics();
                // No Wi-Fi scan; only query the associated AP when there is plenty of HLS reserve.
                if(d.queue_count==4 && !d.queue_unknown && d.queue_ms>=8000){
                    wifi_ap_record_t ap{};
                    const esp_err_t err=esp_wifi_sta_get_ap_info(&ap);
                    const int rssi=ap.rssi;
                    const bool ok=err==ESP_OK && rssi<0 && rssi>=-127;
                    {std::lock_guard<std::mutex> g(s_diag_mutex);s_diag.rssi_valid=ok;s_diag.rssi=ok?rssi:0;s_diag.rssi_sample_us=esp_timer_get_time();}
                    next_rssi_us=esp_timer_get_time()+(ok?5000000LL:30000000LL);
                }
            }
            vTaskDelay(pdMS_TO_TICKS(80));
            continue;
        }
        if (media_url.empty()) {
            std::string master;
            if(resolved_once){std::lock_guard<std::mutex> g(s_diag_mutex);++s_diag.recoveries;}
            resolved_once=true;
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
            const bool http_ok=http_request(list.segments[i], body, &http_status);
            if (!http_ok || body.used < 188 || seg.data[0] != 0x47) {
                if(http_ok){std::lock_guard<std::mutex> g(s_diag_mutex);++s_diag.errors;}
                free(seg.data);
                if (s_stop.load() || ctx.cancel.load()) return;
                ESP_LOGW(TAG, "Segment %lld unavailable (HTTP %d); refreshing live playlist", static_cast<long long>(seq), http_status);
                // Expired segments must not be retried forever. Retry other failures via a fresh playlist.
                if (http_status == 404 || http_status == 410) last = seq;
                failed = true;
                break;
            }
            seg.size = body.used;
            {
                std::lock_guard<std::mutex> lock(s_segment_mutex);
                ++s_segment_info.count;
                s_segment_info.bytes = static_cast<uint32_t>(seg.size);
                s_segment_info.sequence = seq;
            }
            const unsigned download_ms = static_cast<unsigned>((xTaskGetTickCount() - download_started) * portTICK_PERIOD_MS);
            {
                const auto stack_free=uxTaskGetStackHighWaterMark(nullptr);
                std::lock_guard<std::mutex> g(s_diag_mutex);
                s_diag.download_ms=download_ms;s_diag.duration_ms=seg.duration_ms;
                s_diag.max_ms=std::max<uint32_t>(s_diag.max_ms, static_cast<uint32_t>(download_ms));s_diag.download_sum_ms+=download_ms;
                s_diag.total_bytes+=seg.size;++s_diag.downloaded;
                s_diag.last_bytes=static_cast<uint32_t>(seg.size);s_diag.last_sequence=seq;
                s_diag.rx_kbps=download_ms?static_cast<uint32_t>(seg.size*8ULL/download_ms):0;
                s_diag.net_stack=stack_free;
            }
            // Reserve accounting before publication: consumer may receive immediately.
            account_queue(seg.duration_ms,true);
            bool sent = false;
            while ((!s_stop.load() && !ctx.cancel.load())) {
                if (xQueueSend(ctx.queue, &seg, pdMS_TO_TICKS(100)) == pdTRUE) { sent = true; break; }
            }
            if (!sent) { account_queue(seg.duration_ms,false); free(seg.data); return; }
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
        uint32_t underruns = __atomic_load_n(&dac_underruns, __ATOMIC_RELAXED);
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
                    reset_levels(active_rate);
                    if (played) {++s_rebuffers;sample_queue(0);}
                    s_state.store(State::CONNECTING);
                    ESP_LOGW(TAG, "HLS rebuffer #%u", s_rebuffers.load());
                }
                continue;
            }
            account_queue(seg.duration_ms,false);
            sample_queue(uxQueueMessagesWaiting(queue));
            if (buffering) {
                buffering = false;
                underruns = __atomic_load_n(&dac_underruns, __ATOMIC_RELAXED);
                s_state.store(State::PLAYING);
                ESP_LOGI(TAG, "HLS playback start, buffered=%u", static_cast<unsigned>(count));
            }
            s_buffered.store(uxQueueMessagesWaiting(queue));
            if (previous >= 0 && seg.sequence != previous + 1) {
                {std::lock_guard<std::mutex> g(s_diag_mutex);++s_diag.gaps;}
                ESP_LOGW(TAG, "HLS sequence discontinuity");
                reset_levels(active_rate);
                OpenFmMetadata::reset();
                esp_audio_simple_dec_close(decoder);
                decoder = nullptr;
                if (esp_audio_simple_dec_open(&dec_cfg, &decoder) != ESP_AUDIO_ERR_OK || !decoder) {
                    free(seg.data); decode_failed = true; {std::lock_guard<std::mutex> g(s_diag_mutex);++s_diag.decoder_errors;} break;
                }
            }
            // Match ESP32-S3: full MPEG-TS bytes divided by EXTINF duration.
            // Publish at consumption time, not when a future segment is downloaded.
            s_ts_kbps.store(seg.duration_ms >= 500
                ? static_cast<uint32_t>(static_cast<uint64_t>(seg.size) * 8ULL / seg.duration_ms) : 0);
            const uint32_t i2s_before=diagnostics().i2s_errors;
            const bool ok = decode_segment(decoder, seg.data, seg.size, active_rate, active_bits, active_channels);
            previous = seg.sequence;
            free(seg.data);
            OpenFmMetadata::publish_diagnostics();
            if (!ok) { if (!s_stop.load()) {decode_failed = true;std::lock_guard<std::mutex> g(s_diag_mutex);if(s_diag.i2s_errors==i2s_before)++s_diag.decoder_errors;} break; }
            played = true;
            s_buffered.store(uxQueueMessagesWaiting(queue));
            const uint32_t now = __atomic_load_n(&dac_underruns, __ATOMIC_RELAXED);
            ESP_LOGI(TAG, "Played HLS segment %lld; queue=%u; rebuffer=%u; DMA underrun delta=%lu",
                     static_cast<long long>(previous), s_buffered.load(), s_rebuffers.load(), static_cast<unsigned long>(now - underruns));
            underruns = now;
        }
        // Stop producer and wait until it has released all local objects before freeing queue.
        ctx.cancel.store(true);
        while (!ctx.done.load()) vTaskDelay(pdMS_TO_TICKS(50));
        Segment leftover{};
        while (xQueueReceive(queue, &leftover, 0) == pdTRUE) {account_queue(leftover.duration_ms,false);free(leftover.data);}
        vQueueDelete(queue);
        s_buffered.store(0);
        if (decode_failed) ESP_LOGE(TAG, "Audio decoding stopped after error");
    } while (false);

    s_state.store(State::STOPPING);
    if (decoder) esp_audio_simple_dec_close(decoder);
    dac_close();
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
    {
        std::lock_guard<std::mutex> lock(s_segment_mutex);
        s_segment_info = {0, 0, -1};
    }
    s_pcm_format.store(0);
    {std::lock_guard<std::mutex> g(s_diag_mutex);s_diag=Diagnostics{};s_diag.started_us=esp_timer_get_time();}
    reset_levels();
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

void set_muted(bool muted) { s_muted.store(muted); }

bool is_running() { return s_running.load(); }
State state() { return s_state.load(); }
unsigned buffered_segments() { return s_buffered.load(); }
unsigned rebuffer_count() { return s_rebuffers.load(); }
AudioInfo audio_info()
{
    const uint32_t pcm = s_pcm_format.load();
    return {s_ts_kbps.load(), pcm >> 8, static_cast<uint8_t>(pcm & 0xff)};
}

SegmentInfo segment_info()
{
    std::lock_guard<std::mutex> lock(s_segment_mutex);
    return s_segment_info;
}

Diagnostics diagnostics(){std::lock_guard<std::mutex> g(s_diag_mutex);return s_diag;}
LevelInfo take_levels(){std::lock_guard<std::mutex> g(s_level_mutex);const auto out=s_levels;s_levels.peak[0]=s_levels.peak[1]=0;return out;}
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
