#include "OpenFM.hpp"
#include "OpenFmCatalog.hpp"
#include "OpenFmEngine.hpp"
#include "OpenFmMetadata.h"
#include "board.h"
#include <cstdio>
#include <cstring>
#include <cstdlib>

#ifdef ESP_UTILS_LOG_TAG
#undef ESP_UTILS_LOG_TAG
#endif
#define ESP_UTILS_LOG_TAG "BS:OpenFM"
#include "esp_lib_utils.h"

LV_IMG_DECLARE(img_app_musicplayer);

namespace esp_brookesia::apps {

OpenFM *OpenFM::_instance = nullptr;

OpenFM *OpenFM::requestInstance(bool use_status_bar, bool use_navigation_bar)
{
    if (_instance == nullptr) {
        _instance = new OpenFM(use_status_bar, use_navigation_bar);
    }
    return _instance;
}

OpenFM::OpenFM(bool use_status_bar, bool use_navigation_bar)
    : App("OpenFM", &img_app_musicplayer, true, use_status_bar, use_navigation_bar)
{
}

bool OpenFM::init() { return true; }
bool OpenFM::deinit() { return close(); }
bool OpenFM::pause() { return true; }
bool OpenFM::resume() { return true; }

bool OpenFM::run()
{
    _station_index = 0; // 90s Dance / OFM168 - first entry in supplied catalog
    _number_len = 0;
    _number[0] = '\0';

    lv_obj_t *screen = lv_scr_act();
    lv_obj_set_style_bg_color(screen, lv_color_hex(0x071426), 0);
    lv_obj_set_style_bg_opa(screen, LV_OPA_COVER, 0);

    lv_obj_t *root = lv_obj_create(screen);
    lv_obj_set_size(root, lv_pct(100), lv_pct(100));
    lv_obj_center(root);
    lv_obj_set_style_bg_opa(root, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(root, 0, 0);
    lv_obj_set_style_pad_all(root, 14, 0);
    lv_obj_set_flex_flow(root, LV_FLEX_FLOW_ROW);
    lv_obj_set_style_pad_column(root, 16, 0);

    // Left panel: station information and volume.
    lv_obj_t *left = lv_obj_create(root);
    lv_obj_set_size(left, lv_pct(55), lv_pct(100));
    lv_obj_set_style_bg_color(left, lv_color_hex(0x10243B), 0);
    lv_obj_set_style_radius(left, 18, 0);
    lv_obj_set_style_border_color(left, lv_color_hex(0x1C7892), 0);
    lv_obj_set_style_border_width(left, 1, 0);
    lv_obj_set_style_pad_all(left, 18, 0);

    lv_obj_t *title = lv_label_create(left);
    lv_label_set_text(title, "OpenFM  |  INTERNET RADIO");
    lv_obj_set_style_text_font(title, &lv_font_montserrat_24, 0);
    lv_obj_set_style_text_color(title, lv_color_hex(0x00FF7B), 0);
    lv_obj_align(title, LV_ALIGN_TOP_LEFT, 0, 0);

    _station_label = lv_label_create(left);
    lv_obj_set_width(_station_label, lv_pct(100));
    lv_obj_set_style_text_font(_station_label, &lv_font_montserrat_32, 0);
    lv_obj_set_style_text_color(_station_label, lv_color_hex(0xFFD700), 0);
    lv_obj_align(_station_label, LV_ALIGN_TOP_LEFT, 0, 65);

    _id_label = lv_label_create(left);
    lv_obj_set_style_text_font(_id_label, &lv_font_montserrat_22, 0);
    lv_obj_set_style_text_color(_id_label, lv_color_hex(0x00FFFF), 0);
    lv_obj_align(_id_label, LV_ALIGN_TOP_LEFT, 0, 115);

    _status_label = lv_label_create(left);
    lv_label_set_text(
        _status_label,
        "Wi-Fi systemowe: korzystamy z polaczenia ESP-Brookesia\n"
        "Silnik HLS/AAC: integracja audio w toku");
    lv_obj_set_width(_status_label, lv_pct(100));
    lv_obj_set_style_text_font(_status_label, &lv_font_montserrat_16, 0);
    lv_obj_set_style_text_color(_status_label, lv_color_hex(0xFFA600), 0);
    lv_obj_align(_status_label, LV_ALIGN_TOP_LEFT, 0, 165);

    lv_obj_t *artist_caption = lv_label_create(left);
    lv_label_set_text(artist_caption, "WYKONAWCA");
    lv_obj_set_style_text_color(artist_caption, lv_color_hex(0x00FFFF), 0);
    lv_obj_align(artist_caption, LV_ALIGN_TOP_LEFT, 0, 228);
    _artist_label = lv_label_create(left);
    lv_obj_set_width(_artist_label, lv_pct(100));
    lv_obj_set_style_text_font(_artist_label, &lv_font_montserrat_24, 0);
    lv_obj_set_style_text_color(_artist_label, lv_color_hex(0xFFFFFF), 0);
    lv_label_set_long_mode(_artist_label, LV_LABEL_LONG_SCROLL_CIRCULAR);
    lv_obj_align(_artist_label, LV_ALIGN_TOP_LEFT, 0, 254);
    lv_label_set_text(_artist_label, "-");

    lv_obj_t *track_caption = lv_label_create(left);
    lv_label_set_text(track_caption, "TYTUL UTWORU");
    lv_obj_set_style_text_color(track_caption, lv_color_hex(0x00FFFF), 0);
    lv_obj_align(track_caption, LV_ALIGN_TOP_LEFT, 0, 300);
    _track_label = lv_label_create(left);
    lv_obj_set_width(_track_label, lv_pct(100));
    lv_obj_set_style_text_font(_track_label, &lv_font_montserrat_24, 0);
    lv_obj_set_style_text_color(_track_label, lv_color_hex(0xFFFFFF), 0);
    lv_label_set_long_mode(_track_label, LV_LABEL_LONG_SCROLL_CIRCULAR);
    lv_obj_align(_track_label, LV_ALIGN_TOP_LEFT, 0, 326);
    lv_label_set_text(_track_label, "-");
    _metadata_version = UINT32_MAX;

    _audio_info_label = lv_label_create(left);
    lv_obj_set_width(_audio_info_label, lv_pct(100));
    lv_obj_set_style_text_font(_audio_info_label, &lv_font_montserrat_16, 0);
    lv_obj_set_style_text_color(_audio_info_label, lv_color_hex(0xFF00FF), 0);
    lv_obj_align(_audio_info_label, LV_ALIGN_TOP_LEFT, 0, 366);
    lv_label_set_text(_audio_info_label, "TS: -- kb/s  |  Hz: --  |  PCM: -- bit");

    lv_obj_t *volume_title = lv_label_create(left);
    lv_label_set_text(volume_title, "GLOSNOSC SYSTEMOWA");
    lv_obj_set_style_text_color(volume_title, lv_color_hex(0x9CFF29), 0);
    lv_obj_align(volume_title, LV_ALIGN_BOTTOM_LEFT, 0, -72);

    _volume_label = lv_label_create(left);
    lv_obj_set_style_text_color(_volume_label, lv_color_hex(0x9CFF29), 0);
    lv_obj_align(_volume_label, LV_ALIGN_BOTTOM_RIGHT, 0, -72);

    _volume_slider = lv_slider_create(left);
    lv_obj_set_width(_volume_slider, lv_pct(100));
    lv_obj_align(_volume_slider, LV_ALIGN_BOTTOM_MID, 0, -30);
    lv_slider_set_range(_volume_slider, 0, 100);

    int volume = board_codec_volume_get();
    if (volume < 0) {
        volume = 0;
    }
    if (volume > 100) {
        volume = 100;
    }
    lv_slider_set_value(_volume_slider, volume, LV_ANIM_OFF);
    lv_label_set_text_fmt(_volume_label, "%d%%", volume);
    lv_obj_add_event_cb(_volume_slider, volume_event, LV_EVENT_VALUE_CHANGED, this);

    // Right panel: station navigation and numeric keypad.
    lv_obj_t *right = lv_obj_create(root);
    lv_obj_set_size(right, lv_pct(42), lv_pct(100));
    lv_obj_set_style_bg_color(right, lv_color_hex(0x10243B), 0);
    lv_obj_set_style_radius(right, 18, 0);
    lv_obj_set_style_border_color(right, lv_color_hex(0x1C7892), 0);
    lv_obj_set_style_border_width(right, 1, 0);
    lv_obj_set_style_pad_all(right, 12, 0);

    lv_obj_t *step_prev = lv_button_create(right);
    lv_obj_set_size(step_prev, lv_pct(46), 48);
    lv_obj_align(step_prev, LV_ALIGN_TOP_LEFT, 0, 0);
    lv_obj_t *prev_label = lv_label_create(step_prev);
    lv_label_set_text(prev_label, LV_SYMBOL_LEFT " POPRZEDNIA");
    lv_obj_center(prev_label);
    lv_obj_add_event_cb(step_prev, station_step_event, LV_EVENT_CLICKED, this);
    lv_obj_set_user_data(step_prev, reinterpret_cast<void *>(static_cast<intptr_t>(-1)));

    lv_obj_t *step_next = lv_button_create(right);
    lv_obj_set_size(step_next, lv_pct(46), 48);
    lv_obj_align(step_next, LV_ALIGN_TOP_RIGHT, 0, 0);
    lv_obj_t *next_label = lv_label_create(step_next);
    lv_label_set_text(next_label, "NASTEPNA " LV_SYMBOL_RIGHT);
    lv_obj_center(next_label);
    lv_obj_add_event_cb(step_next, station_step_event, LV_EVENT_CLICKED, this);
    lv_obj_set_user_data(step_next, reinterpret_cast<void *>(static_cast<intptr_t>(1)));

    _input_label = lv_label_create(right);
    lv_label_set_recolor(_input_label, true);
    lv_label_set_text(_input_label, "Numer stacji (1-200): #00FFFF -#");
    lv_obj_align(_input_label, LV_ALIGN_TOP_MID, 0, 58);
    lv_obj_set_style_text_color(_input_label, lv_color_hex(0xFFFF00), 0);

    // IMPORTANT: "\n" separates rows in LVGL button-matrix maps.
    // Without row separators LVGL puts all keys into one long row.
    static const char *keypad_map[] = {
        "1", "2", "3", "\n",
        "4", "5", "6", "\n",
        "7", "8", "9", "\n",
        "C", "0", "OK", ""
    };

    lv_obj_t *keypad = lv_buttonmatrix_create(right);
    lv_buttonmatrix_set_map(keypad, keypad_map);
    lv_obj_set_size(keypad, lv_pct(100), lv_pct(72));
    lv_obj_align(keypad, LV_ALIGN_BOTTOM_MID, 0, 0);

    // Dark keypad styling to match the OpenFM screen.
    lv_obj_set_style_bg_color(keypad, lv_color_hex(0x10243B), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(keypad, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_border_width(keypad, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_all(keypad, 5, LV_PART_MAIN);
    lv_obj_set_style_pad_row(keypad, 7, LV_PART_MAIN);
    lv_obj_set_style_pad_column(keypad, 7, LV_PART_MAIN);

    lv_obj_set_style_bg_color(keypad, lv_color_hex(0x183A58), LV_PART_ITEMS);
    lv_obj_set_style_bg_opa(keypad, LV_OPA_COVER, LV_PART_ITEMS);
    lv_obj_set_style_border_color(keypad, lv_color_hex(0x28799A), LV_PART_ITEMS);
    lv_obj_set_style_border_width(keypad, 1, LV_PART_ITEMS);
    lv_obj_set_style_radius(keypad, 10, LV_PART_ITEMS);
    lv_obj_set_style_text_color(keypad, lv_color_hex(0x00FFFF), LV_PART_ITEMS);
    lv_obj_set_style_text_font(keypad, &lv_font_montserrat_24, LV_PART_ITEMS);

    lv_obj_set_style_bg_color(
        keypad, lv_color_hex(0x087FAF), static_cast<lv_style_selector_t>(LV_PART_ITEMS) | static_cast<lv_style_selector_t>(LV_STATE_PRESSED));
    lv_obj_add_event_cb(keypad, keypad_event, LV_EVENT_VALUE_CHANGED, this);

    refresh_station();
    _status_timer = lv_timer_create(status_timer_cb, 500, this);
    start_selected_station();
    ESP_UTILS_LOGI("OpenFM UI ready; starting selected station through native HLS/AAC engine");
    return true;
}

void OpenFM::refresh_station()
{
    const auto &s = openfm::station(_station_index);
    lv_label_set_text(_station_label, s.name);
    if (s.fixed_id) {
        lv_label_set_text_fmt(
            _id_label, "OFM%u  |  %u / %u", s.fixed_id,
            static_cast<unsigned>(_station_index + 1),
            static_cast<unsigned>(openfm::station_count()));
    } else {
        lv_label_set_text_fmt(
            _id_label, "BRAK POTWIERDZONEGO ID  |  %u / %u",
            static_cast<unsigned>(_station_index + 1),
            static_cast<unsigned>(openfm::station_count()));
    }
}

void OpenFM::select_station(size_t index)
{
    if (index >= openfm::station_count()) {
        index = 0;
    }
    _station_index = index;
    refresh_station();
    start_selected_station();
}

void OpenFM::start_selected_station()
{
    const auto &station = openfm::station(_station_index);
    if (_artist_label) lv_label_set_text(_artist_label, "-");
    if (_track_label) lv_label_set_text(_track_label, "-");
    if (_audio_info_label) lv_label_set_text(_audio_info_label, "TS: -- kb/s  |  Hz: --  |  PCM: -- bit");
    _metadata_version = UINT32_MAX;
    if (!station.fixed_id) {
        _pending_channel_id = 0;
        openfm_engine::stop();
        lv_label_set_text(_status_label, "Ta stacja nie ma potwierdzonego ID OpenFM.");
        return;
    }

    _pending_channel_id = station.fixed_id;
    if (openfm_engine::is_running()) {
        openfm_engine::stop();
        lv_label_set_text(_status_label, "Przelaczanie stacji...");
    } else if (openfm_engine::start(_pending_channel_id)) {
        _pending_channel_id = 0;
        lv_label_set_text(_status_label, "Laczenie z OpenFM...");
    } else {
        lv_label_set_text(_status_label, "Nie mozna uruchomic odtwarzacza.");
    }
}

void OpenFM::status_timer_cb(lv_timer_t *timer)
{
    auto *self = static_cast<OpenFM *>(lv_timer_get_user_data(timer));
    if (!self || !self->_status_label) return;

    if (self->_pending_channel_id && !openfm_engine::is_running() &&
        (openfm_engine::state() == openfm_engine::State::STOPPED ||
         openfm_engine::state() == openfm_engine::State::ERROR)) {
        if (openfm_engine::start(self->_pending_channel_id)) {
            self->_pending_channel_id = 0;
        }
    }
    if (!openfm::station(self->_station_index).fixed_id) return;
    if (self->_pending_channel_id) return;
    char status[160];
    if (openfm_engine::state() == openfm_engine::State::PLAYING ||
        openfm_engine::state() == openfm_engine::State::CONNECTING) {
        snprintf(status, sizeof(status), "%s | Bufor: %u/4 | Przerwy: %u",
            openfm_engine::state_text(), openfm_engine::buffered_segments(), openfm_engine::rebuffer_count());
    } else {
        snprintf(status, sizeof(status), "%s", openfm_engine::state_text());
    }
    if (strcmp(lv_label_get_text(self->_status_label), status) != 0) {
        lv_label_set_text(self->_status_label, status);
    }
    if (self->_audio_info_label) {
        const auto info = openfm_engine::audio_info();
        char kbps[16] = "--", hz[16] = "--", bits[8] = "--", line[100];
        if (openfm_engine::state() == openfm_engine::State::PLAYING) {
            if (info.ts_kbps) snprintf(kbps, sizeof(kbps), "%lu", static_cast<unsigned long>(info.ts_kbps));
            if (info.sample_rate) snprintf(hz, sizeof(hz), "%lu", static_cast<unsigned long>(info.sample_rate));
            if (info.bits_per_sample) snprintf(bits, sizeof(bits), "%u", static_cast<unsigned>(info.bits_per_sample));
        }
        snprintf(line, sizeof(line), "TS: %s kb/s  |  Hz: %s  |  PCM: %s bit", kbps, hz, bits);
        if (strcmp(lv_label_get_text(self->_audio_info_label), line) != 0)
            lv_label_set_text(self->_audio_info_label, line);
    }
    if (self->_artist_label && self->_track_label && openfm_engine::state() == openfm_engine::State::PLAYING) {
        std::string artist, title;
        uint32_t version = 0;
        OpenFmMetadata::snapshot(artist, title, version);
        if (version != self->_metadata_version) {
            self->_metadata_version = version;
            lv_label_set_text(self->_artist_label, artist.empty() ? "-" : artist.c_str());
            lv_label_set_text(self->_track_label, title.empty() ? "-" : title.c_str());
        }
    }
}

void OpenFM::append_digit(char digit)
{
    if (_number_len >= 3) {
        return;
    }
    _number[_number_len++] = digit;
    _number[_number_len] = '\0';
    lv_label_set_text_fmt(_input_label, "Numer stacji (1-200): #00FFFF %s#", _number);
}

void OpenFM::commit_number()
{
    if (!_number_len) {
        return;
    }

    const int number = atoi(_number);
    if (number >= 1 && number <= static_cast<int>(openfm::station_count())) {
        select_station(static_cast<size_t>(number - 1));
    } else {
        lv_label_set_text_fmt(_status_label, "Podaj numer od 1 do %u.", static_cast<unsigned>(openfm::station_count()));
    }

    _number_len = 0;
    _number[0] = '\0';
    lv_label_set_text(_input_label, "Numer stacji (1-200): #00FFFF -#");
}

void OpenFM::keypad_event(lv_event_t *event)
{
    auto *self = static_cast<OpenFM *>(lv_event_get_user_data(event));
    auto *matrix = static_cast<lv_obj_t *>(lv_event_get_target(event));
    if (!self || !matrix) {
        return;
    }

    const uint16_t id = lv_buttonmatrix_get_selected_button(matrix);
    const char *text = lv_buttonmatrix_get_button_text(matrix, id);
    if (!text) {
        return;
    }

    if (strcmp(text, "C") == 0) {
        self->_number_len = 0;
        self->_number[0] = '\0';
        lv_label_set_text(self->_input_label, "Numer stacji (1-200): #00FFFF -#");
    } else if (strcmp(text, "OK") == 0) {
        self->commit_number();
    } else if (text[0] >= '0' && text[0] <= '9' && text[1] == '\0') {
        self->append_digit(text[0]);
    }
}

void OpenFM::station_step_event(lv_event_t *event)
{
    auto *self = static_cast<OpenFM *>(lv_event_get_user_data(event));
    auto *button = static_cast<lv_obj_t *>(lv_event_get_target(event));
    if (!self || !button) {
        return;
    }

    const intptr_t step = reinterpret_cast<intptr_t>(lv_obj_get_user_data(button));
    int next = static_cast<int>(self->_station_index) + static_cast<int>(step);
    if (next < 0) {
        next = static_cast<int>(openfm::station_count()) - 1;
    }
    if (next >= static_cast<int>(openfm::station_count())) {
        next = 0;
    }
    self->select_station(static_cast<size_t>(next));
}

void OpenFM::volume_event(lv_event_t *event)
{
    auto *self = static_cast<OpenFM *>(lv_event_get_user_data(event));
    auto *slider = static_cast<lv_obj_t *>(lv_event_get_target(event));
    if (!self || !slider) {
        return;
    }

    const int value = lv_slider_get_value(slider);
    board_codec_volume_set(value, nullptr);
    lv_label_set_text_fmt(self->_volume_label, "%d%%", value);
}

bool OpenFM::back() { return notifyCoreClosed(); }
bool OpenFM::close()
{
    openfm_engine::stop();
    _pending_channel_id = 0;
    _artist_label = nullptr;
    _track_label = nullptr;
    _audio_info_label = nullptr;
    if (_status_timer) {
        lv_timer_delete(_status_timer);
        _status_timer = nullptr;
    }
    return true;
}

ESP_UTILS_REGISTER_PLUGIN_WITH_CONSTRUCTOR(systems::base::App, OpenFM, "OpenFM", []() {
    return std::shared_ptr<OpenFM>(OpenFM::requestInstance(), [](OpenFM *) {});
})

} // namespace esp_brookesia::apps
