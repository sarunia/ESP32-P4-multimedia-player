#include "OpenFM.hpp"
#include "OpenFmCatalog.hpp"
#include "OpenFmEngine.hpp"
#include "OpenFmMetadata.h"
#include "board.h"
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <ctime>
#include "OpenFmClockDigits.hpp"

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
    _paused = false;
    _exit_requested = false;
    _muted = false;
    openfm_engine::set_muted(false);
    _clock_last[0] = 0;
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
    lv_obj_clear_flag(root, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_flex_flow(root, LV_FLEX_FLOW_ROW);
    lv_obj_set_style_pad_column(root, 16, 0);

    // Left panel: station information and volume.
    lv_obj_t *left = lv_obj_create(root);
    lv_obj_set_size(left, 0, lv_pct(100));
    lv_obj_set_flex_grow(left, 55);
    lv_obj_set_style_bg_color(left, lv_color_hex(0x10243B), 0);
    lv_obj_set_style_radius(left, 18, 0);
    lv_obj_set_style_border_color(left, lv_color_hex(0x1C7892), 0);
    lv_obj_set_style_border_width(left, 1, 0);
    lv_obj_set_style_pad_all(left, 10, 0);
    lv_obj_clear_flag(left, LV_OBJ_FLAG_SCROLLABLE);
    auto make_view = [left]() {
        lv_obj_t *view = lv_obj_create(left);
        lv_obj_set_size(view, lv_pct(100), lv_pct(100));
        lv_obj_set_style_bg_opa(view, LV_OPA_TRANSP, 0);
        lv_obj_set_style_border_width(view, 0, 0);
        lv_obj_set_style_pad_all(view, 0, 0);
        lv_obj_clear_flag(view, LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_align(view, LV_ALIGN_TOP_LEFT, 0, 0);
        return view;
    };
    _info_view = make_view();
    _list_view = make_view();
    lv_obj_add_flag(_list_view, LV_OBJ_FLAG_HIDDEN);
    lv_obj_set_flex_flow(_list_view, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(_list_view, 6, 0);
    lv_obj_t *list_title = lv_label_create(_list_view);
    lv_label_set_text(list_title, "OpenFM | LISTA STACJI");
    lv_obj_set_style_text_font(list_title, &lv_font_montserrat_24, 0);
    lv_obj_set_style_text_color(list_title, lv_color_hex(0x00FF7B), 0);


    lv_obj_t *title = lv_label_create(_info_view);
    lv_label_set_text(title, "OpenFM  |  INTERNET RADIO");
    lv_obj_set_style_text_font(title, &lv_font_montserrat_24, 0);
    lv_obj_set_style_text_color(title, lv_color_hex(0x00FF7B), 0);
    lv_obj_align(title, LV_ALIGN_TOP_LEFT, 0, 0);

    _station_label = lv_label_create(_info_view);
    lv_obj_set_width(_station_label, lv_pct(100));
    lv_obj_set_style_text_font(_station_label, &lv_font_montserrat_32, 0);
    lv_obj_set_style_text_color(_station_label, lv_color_hex(0xFFD700), 0);
    lv_obj_align(_station_label, LV_ALIGN_TOP_LEFT, 0, 65);

    _id_label = lv_label_create(_info_view);
    lv_obj_set_style_text_font(_id_label, &lv_font_montserrat_22, 0);
    lv_obj_set_style_text_color(_id_label, lv_color_hex(0xFF5050), 0);
    lv_obj_align(_id_label, LV_ALIGN_TOP_LEFT, 0, 115);

    _status_label = lv_label_create(_info_view);
    lv_label_set_text(_status_label, "Laczenie z OpenFM...");
    lv_obj_set_width(_status_label, lv_pct(100));
    lv_obj_set_style_text_font(_status_label, &lv_font_montserrat_16, 0);
    lv_obj_set_style_text_color(_status_label, lv_color_hex(0xFFA600), 0);
    lv_obj_align(_status_label, LV_ALIGN_TOP_LEFT, 0, 339);

    lv_obj_t *artist_caption = lv_label_create(_info_view);
    lv_label_set_text(artist_caption, "WYKONAWCA");
    lv_obj_set_style_text_color(artist_caption, lv_color_hex(0x00FFFF), 0);
    lv_obj_align(artist_caption, LV_ALIGN_TOP_LEFT, 0, 177);
    _artist_label = lv_label_create(_info_view);
    lv_obj_set_width(_artist_label, lv_pct(100));
    lv_obj_set_style_text_font(_artist_label, &lv_font_montserrat_24, 0);
    lv_obj_set_style_text_color(_artist_label, lv_color_hex(0xFFFFFF), 0);
    lv_label_set_long_mode(_artist_label, LV_LABEL_LONG_SCROLL_CIRCULAR);
    lv_obj_align(_artist_label, LV_ALIGN_TOP_LEFT, 0, 203);
    lv_label_set_text(_artist_label, "-");

    lv_obj_t *track_caption = lv_label_create(_info_view);
    lv_label_set_text(track_caption, "TYTUL UTWORU");
    lv_obj_set_style_text_color(track_caption, lv_color_hex(0x00FFFF), 0);
    lv_obj_align(track_caption, LV_ALIGN_TOP_LEFT, 0, 249);
    _track_label = lv_label_create(_info_view);
    lv_obj_set_width(_track_label, lv_pct(100));
    lv_obj_set_style_text_font(_track_label, &lv_font_montserrat_24, 0);
    lv_obj_set_style_text_color(_track_label, lv_color_hex(0xFFFFFF), 0);
    lv_label_set_long_mode(_track_label, LV_LABEL_LONG_SCROLL_CIRCULAR);
    lv_obj_align(_track_label, LV_ALIGN_TOP_LEFT, 0, 275);
    lv_label_set_text(_track_label, "-");
    _metadata_version = UINT32_MAX;

    _audio_info_label = lv_label_create(_info_view);
    lv_obj_set_width(_audio_info_label, lv_pct(100));
    lv_obj_set_style_text_font(_audio_info_label, &lv_font_montserrat_16, 0);
    lv_obj_set_style_text_color(_audio_info_label, lv_color_hex(0xFF00FF), 0);
    lv_obj_align(_audio_info_label, LV_ALIGN_TOP_LEFT, 0, 315);
    lv_label_set_text(_audio_info_label, "TS: -- kb/s  |  Hz: --  |  PCM: -- bit");

    _segment_info_label = lv_label_create(_info_view);
    lv_obj_set_width(_segment_info_label, lv_pct(100));
    lv_obj_set_style_text_font(_segment_info_label, &lv_font_montserrat_16, 0);
    lv_obj_set_style_text_color(_segment_info_label, lv_color_hex(0xB0C4DE), 0);
    lv_obj_align(_segment_info_label, LV_ALIGN_TOP_LEFT, 0, 363);
    lv_label_set_text(_segment_info_label, "Seg.: -- | Bajty: -- | Seq: --");

    lv_obj_t *volume_title = lv_label_create(_info_view);
    lv_label_set_text(volume_title, "GLOSNOSC SYSTEMOWA");
    lv_obj_set_style_text_color(volume_title, lv_color_hex(0x9CFF29), 0);
    lv_obj_align(volume_title, LV_ALIGN_BOTTOM_LEFT, 0, -72);

    _volume_label = lv_label_create(_info_view);
    lv_obj_set_style_text_color(_volume_label, lv_color_hex(0x9CFF29), 0);
    lv_obj_align(_volume_label, LV_ALIGN_BOTTOM_RIGHT, 0, -72);

    _volume_slider = lv_slider_create(_info_view);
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
    lv_obj_set_size(right, 0, lv_pct(100));
    lv_obj_set_flex_grow(right, 42);
    lv_obj_set_style_bg_color(right, lv_color_hex(0x10243B), 0);
    lv_obj_set_style_radius(right, 18, 0);
    lv_obj_set_style_border_color(right, lv_color_hex(0x1C7892), 0);
    lv_obj_set_style_border_width(right, 1, 0);
    lv_obj_set_style_pad_all(right, 12, 0);

    // Selection panel: numeric display, scrollable catalog, keypad.
    lv_obj_clear_flag(right, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_flex_flow(right, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(right, 6, 0);
    lv_obj_t *caption = lv_label_create(right);
    lv_label_set_text(caption, "WYBOR STACJI | 1-200");
    lv_obj_set_style_text_color(caption, lv_color_hex(0xFFFF00), 0);
    lv_obj_t *entry = lv_obj_create(right);
    lv_obj_remove_style_all(entry);
    lv_obj_set_size(entry, lv_pct(100), 42);
    lv_obj_clear_flag(entry, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_flex_flow(entry, LV_FLEX_FLOW_ROW);
    lv_obj_set_style_pad_column(entry, 12, 0);
    _input_label = lv_label_create(entry);
    lv_obj_set_size(_input_label, 0, 42);
    lv_obj_set_flex_grow(_input_label, 1);
    lv_obj_set_style_bg_color(_input_label, lv_color_hex(0x071426), 0);
    lv_obj_set_style_bg_opa(_input_label, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(_input_label, 8, 0);
    lv_obj_set_style_pad_all(_input_label, 4, 0);
    lv_obj_set_style_text_align(_input_label, LV_TEXT_ALIGN_RIGHT, 0);
    lv_obj_set_style_text_font(_input_label, &lv_font_montserrat_32, 0);
    lv_obj_set_style_text_color(_input_label, lv_color_hex(0x00FFFF), 0);
    lv_obj_t *exit_button = lv_button_create(entry);
    lv_obj_set_size(exit_button, 82, 42);
    lv_obj_set_style_bg_color(exit_button, lv_color_hex(0x351820), 0);
    lv_obj_set_style_border_color(exit_button, lv_color_hex(0xA94A50), 0);
    lv_obj_set_style_border_width(exit_button, 1, 0);
    lv_obj_t *exit_label = lv_label_create(exit_button);
    lv_label_set_text(exit_label, "EXIT");
    lv_obj_set_style_text_color(exit_label, lv_color_hex(0xFF6666), 0);
    lv_obj_set_style_text_font(exit_label, &lv_font_montserrat_16, 0);
    lv_obj_center(exit_label);
    lv_obj_add_event_cb(exit_button, exit_event, LV_EVENT_CLICKED, this);

    _station_list = lv_obj_create(_list_view);
    lv_obj_set_width(_station_list, lv_pct(100));
    // 12 rows x 38 px + 11 gaps x 2 px + 6 px padding = 484 px.
    lv_obj_set_height(_station_list, 484);
    lv_obj_set_flex_flow(_station_list, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_scroll_dir(_station_list, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(_station_list, LV_SCROLLBAR_MODE_AUTO);
    lv_obj_set_style_bg_color(_station_list, lv_color_hex(0x071426), 0);
    lv_obj_set_style_border_width(_station_list, 0, 0);
    lv_obj_set_style_pad_all(_station_list, 3, 0);
    lv_obj_set_style_pad_row(_station_list, 2, 0);
    _highlight_index = 0;
    for (size_t i = 0; i < openfm::station_count(); ++i) {
        lv_obj_t *row = lv_button_create(_station_list);
        lv_obj_set_size(row, lv_pct(100), 38);
        lv_obj_set_style_radius(row, 5, 0);
        lv_obj_set_style_bg_color(row, lv_color_hex(0x183A58), 0);
        lv_obj_set_style_pad_all(row, 5, 0);
        lv_obj_add_event_cb(row, station_row_event, LV_EVENT_CLICKED, this);
        lv_obj_clear_flag(row, LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_t *number = lv_label_create(row);
        lv_obj_set_style_text_font(number, &lv_font_montserrat_16, 0);
        lv_obj_set_style_text_color(number, lv_color_hex(0x00FFFF), 0);
        lv_label_set_text_fmt(number, "%03u", static_cast<unsigned>(i + 1));
        lv_obj_align(number, LV_ALIGN_LEFT_MID, 0, 0);
        lv_obj_t *label = lv_label_create(row);
        lv_obj_set_width(label, lv_pct(100));
        lv_obj_set_style_pad_left(label, 48, 0);
        lv_obj_set_style_text_font(label, &lv_font_montserrat_16, 0);
        lv_obj_set_style_text_color(label, lv_color_hex(0xFFFFFF), 0);
        lv_label_set_long_mode(label, LV_LABEL_LONG_SCROLL_CIRCULAR);
        lv_label_set_text(label, openfm::station(i).name);
        lv_obj_align(label, LV_ALIGN_LEFT_MID, 0, 0);
    }

    static const char *keypad_map[] = {
        "1", "2", "3", LV_SYMBOL_UP, "\n",
        "4", "5", "6", LV_SYMBOL_DOWN, "\n",
        "7", "8", "9", LV_SYMBOL_LEFT, "\n",
        "C", "0", "OK", LV_SYMBOL_RIGHT, ""
    };
    lv_obj_t *keypad = lv_buttonmatrix_create(right);
    lv_buttonmatrix_set_map(keypad, keypad_map);
    lv_obj_set_size(keypad, lv_pct(100), lv_pct(49));
    lv_buttonmatrix_set_button_ctrl_all(keypad, LV_BUTTONMATRIX_CTRL_NO_REPEAT);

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

    // Same geometry, colours and font as the existing numeric buttons.
    lv_obj_t *controls = lv_obj_create(right);
    lv_obj_remove_style_all(controls);
    lv_obj_set_size(controls, lv_pct(100), 56);
    lv_obj_clear_flag(controls, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_flex_flow(controls, LV_FLEX_FLOW_ROW);
    lv_obj_set_style_pad_left(controls, 5, 0);
    lv_obj_set_style_pad_column(controls, 7, 0);
    auto control = [&](const char *symbol, lv_event_cb_t cb, lv_obj_t **label) {
        lv_obj_t *b = lv_button_create(controls);
        lv_obj_set_size(b, 80, lv_pct(100));
        lv_obj_set_style_bg_color(b, lv_color_hex(0x183A58), 0);
        lv_obj_set_style_bg_color(b, lv_color_hex(0x087FAF), LV_STATE_PRESSED);
        lv_obj_set_style_border_color(b, lv_color_hex(0x28799A), 0);
        lv_obj_set_style_border_width(b, 1, 0);
        lv_obj_set_style_radius(b, 10, 0);
        *label = lv_label_create(b);
        lv_label_set_text(*label, symbol);
        lv_obj_set_style_text_color(*label, lv_color_hex(0x00FFFF), 0);
        lv_obj_set_style_text_font(*label, &lv_font_montserrat_24, 0);
        lv_obj_center(*label);
        lv_obj_add_event_cb(b, cb, LV_EVENT_CLICKED, this);
        return b;
    };
    lv_obj_t *mute_button = control(LV_SYMBOL_VOLUME_MAX, mute_event, &_mute_label);
    lv_obj_t *play_button = control(LV_SYMBOL_PAUSE, playback_event, &_play_label);
    // Bottom row: the original view switch and independent clock.
    lv_obj_t *footer = lv_obj_create(right);
    lv_obj_remove_style_all(footer);
    lv_obj_set_size(footer, lv_pct(100), 48);
    lv_obj_clear_flag(footer, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_flex_flow(footer, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(footer, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(footer, 6, 0);
    lv_obj_t *view_button = lv_button_create(footer);
    lv_obj_set_size(view_button, 0, 48);
    lv_obj_set_flex_grow(view_button, 1);
    lv_obj_set_style_pad_all(view_button, 2, 0);
    lv_obj_set_style_bg_color(view_button, lv_color_hex(0x183A58), 0);
    _view_button_label = lv_label_create(view_button);
    lv_label_set_text(_view_button_label, "LISTA STACJI");
    lv_obj_set_style_text_color(_view_button_label, lv_color_hex(0x00FFFF), 0);
    lv_obj_center(_view_button_label);
    lv_obj_add_event_cb(view_button, view_event, LV_EVENT_CLICKED, this);
    _clock_canvas = lv_canvas_create(footer);
    lv_canvas_set_buffer(_clock_canvas, _clock_pixels, 180, 36, LV_COLOR_FORMAT_RGB565);
    lv_obj_clear_flag(_clock_canvas, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_update_layout(root);
    const int32_t key_w = (lv_obj_get_width(keypad) - 10 - 3 * 7) / 4;
    const int32_t key_h = (lv_obj_get_height(keypad) - 10 - 3 * 7) / 4;
    lv_obj_set_width(mute_button, key_w);
    lv_obj_set_width(play_button, key_w);
    lv_obj_set_height(controls, key_h);
    lv_obj_update_layout(root);
    // Anchor footer at the bottom of the right panel, independent of list/info.
    lv_obj_add_flag(footer, LV_OBJ_FLAG_IGNORE_LAYOUT);
    lv_obj_align(footer, LV_ALIGN_BOTTOM_MID, 0, 0);
    update_clock();
    highlight_station(0);
    refresh_station();
    _status_timer = lv_timer_create(status_timer_cb, 500, this);
    start_selected_station();
    ESP_UTILS_LOGI("OpenFM UI ready; starting selected station through native HLS/AAC engine");
    return true;
}

void OpenFM::show_view(bool list)
{
    if (!_list_view || !_info_view || !_view_button_label) return;
    if (list) {
        lv_obj_add_flag(_info_view, LV_OBJ_FLAG_HIDDEN);
        lv_obj_clear_flag(_list_view, LV_OBJ_FLAG_HIDDEN);
        lv_label_set_text(_view_button_label, "ODTWARZANIE / INFO");
        lv_obj_update_layout(_list_view);
        auto *row = lv_obj_get_child(_station_list, static_cast<int32_t>(_highlight_index));
        if (row) lv_obj_scroll_to_view(row, LV_ANIM_OFF);
    } else {
        lv_obj_add_flag(_list_view, LV_OBJ_FLAG_HIDDEN);
        lv_obj_clear_flag(_info_view, LV_OBJ_FLAG_HIDDEN);
        lv_label_set_text(_view_button_label, "LISTA STACJI");
    }
}

void OpenFM::view_event(lv_event_t *event)
{
    auto *self = static_cast<OpenFM *>(lv_event_get_user_data(event));
    if (!self || self->_exit_requested || !self->_list_view) return;
    self->show_view(lv_obj_has_flag(self->_list_view, LV_OBJ_FLAG_HIDDEN));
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
    _paused = false;
    if (_play_label) lv_label_set_text(_play_label, LV_SYMBOL_PAUSE);
    const auto &station = openfm::station(_station_index);
    if (_artist_label) lv_label_set_text(_artist_label, "-");
    if (_track_label) lv_label_set_text(_track_label, "-");
    if (_audio_info_label) lv_label_set_text(_audio_info_label, "TS: -- kb/s  |  Hz: --  |  PCM: -- bit");
    if (_segment_info_label) lv_label_set_text(_segment_info_label, "Seg.: -- | Bajty: -- | Seq: --");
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
    self->update_clock();
    if (self->_exit_requested) {
        if (!openfm_engine::is_running()) {
            if (!self->notifyCoreClosed()) self->_exit_requested = false;
        }
        return;
    }
    if (self->_paused) return;
    if (self->_play_label && !self->_pending_channel_id && !openfm_engine::is_running() &&
        strcmp(lv_label_get_text(self->_play_label), LV_SYMBOL_PLAY) != 0)
        lv_label_set_text(self->_play_label, LV_SYMBOL_PLAY);
    // Follow changes made by the system control center as well as OpenFM.
    if (self->_volume_slider && self->_volume_label) {
        int v = board_codec_volume_get();
        if (v < 0) v = 0;
        if (v > 100) v = 100;
        if (lv_slider_get_value(self->_volume_slider) != v) {
            lv_slider_set_value(self->_volume_slider, v, LV_ANIM_OFF);
            lv_label_set_text_fmt(self->_volume_label, "%d%%", v);
        }
    }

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
    if (self->_segment_info_label) {
        const auto seg = openfm_engine::segment_info();
        char line[100];
        if (seg.count) {
            snprintf(line, sizeof(line), "Seg.: %lu | Bajty: %lu | Seq: %lld",
                static_cast<unsigned long>(seg.count),
                static_cast<unsigned long>(seg.bytes),
                static_cast<long long>(seg.sequence));
        } else {
            snprintf(line, sizeof(line), "Seg.: -- | Bajty: -- | Seq: --");
        }
        if (strcmp(lv_label_get_text(self->_segment_info_label), line) != 0)
            lv_label_set_text(self->_segment_info_label, line);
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

void OpenFM::highlight_station(size_t index)
{
    if (!_station_list || index >= openfm::station_count()) return;
    auto *old = lv_obj_get_child(_station_list, static_cast<int32_t>(_highlight_index));
    if (old) lv_obj_set_style_bg_color(old, lv_color_hex(0x183A58), 0);
    _highlight_index = index;
    auto *row = lv_obj_get_child(_station_list, static_cast<int32_t>(index));
    if (row) {
        lv_obj_set_style_bg_color(row, lv_color_hex(0x087FAF), 0);
        if (!lv_obj_has_flag(_list_view, LV_OBJ_FLAG_HIDDEN))
            lv_obj_scroll_to_view(row, LV_ANIM_OFF);
    }
    lv_label_set_text_fmt(_input_label, "%u", static_cast<unsigned>(index + 1));
}

void OpenFM::append_digit(char digit)
{
    show_view(true);
    if (_number_len >= 3) return;
    _number[_number_len++] = digit;
    _number[_number_len] = '\0';
    const int n = atoi(_number);
    if (n >= 1 && n <= static_cast<int>(openfm::station_count()))
        highlight_station(static_cast<size_t>(n - 1));
    lv_label_set_text(_input_label, _number);
    lv_obj_set_style_text_color(_input_label, lv_color_hex(n >= 1 && n <= static_cast<int>(openfm::station_count()) ? 0x00FFFF : 0xFF6060), 0);
}

void OpenFM::commit_number()
{
    if (_number_len) {
        const int n = atoi(_number);
        if (n < 1 || n > static_cast<int>(openfm::station_count())) return;
        highlight_station(static_cast<size_t>(n - 1));
    }
    _number_len = 0;
    _number[0] = '\0';
    if (_highlight_index != _station_index || !openfm_engine::is_running())
        select_station(_highlight_index);
    lv_obj_set_style_text_color(_input_label, lv_color_hex(0x00FFFF), 0);
    highlight_station(_station_index);
    show_view(false);
}

void OpenFM::station_row_event(lv_event_t *event)
{
    auto *self = static_cast<OpenFM *>(lv_event_get_user_data(event));
    auto *row = static_cast<lv_obj_t *>(lv_event_get_current_target(event));
    if (!self || self->_exit_requested || !row) return;
    self->_number_len = 0;
    self->_number[0] = '\0';
    lv_obj_set_style_text_color(self->_input_label, lv_color_hex(0x00FFFF), 0);
    self->highlight_station(lv_obj_get_index(row));
}

void OpenFM::keypad_event(lv_event_t *event)
{
    auto *self = static_cast<OpenFM *>(lv_event_get_user_data(event));
    auto *matrix = static_cast<lv_obj_t *>(lv_event_get_target(event));
    if (!self || self->_exit_requested || !matrix) return;
    const char *text = lv_buttonmatrix_get_button_text(matrix, lv_buttonmatrix_get_selected_button(matrix));
    if (!text) return;
    if (strcmp(text, "OK") == 0) { self->commit_number(); return; }
    if (text[0] >= '0' && text[0] <= '9' && text[1] == '\0') {
        self->append_digit(text[0]); return;
    }
    self->_number_len = 0;
    self->_number[0] = '\0';
    lv_obj_set_style_text_color(self->_input_label, lv_color_hex(0x00FFFF), 0);
    const int count = static_cast<int>(openfm::station_count());
    if (!count) return;
    if (strcmp(text, "C") == 0) {
        self->highlight_station(self->_station_index);
        self->show_view(false);
        return;
    }
    const bool up = strcmp(text, LV_SYMBOL_UP) == 0;
    const bool down = strcmp(text, LV_SYMBOL_DOWN) == 0;
    const bool left = strcmp(text, LV_SYMBOL_LEFT) == 0;
    const bool right = strcmp(text, LV_SYMBOL_RIGHT) == 0;
    if (!(up || down || left || right)) return;
    const int base = static_cast<int>((left || right) ? self->_station_index : self->_highlight_index);
    const size_t next = static_cast<size_t>((base + (up || left ? -1 : 1) + count) % count);
    if (up || down) self->show_view(true);
    self->highlight_station(next);
    if (left || right) {
        self->select_station(next);
        self->show_view(false);
    }
}

void OpenFM::volume_event(lv_event_t *event)
{
    auto *self = static_cast<OpenFM *>(lv_event_get_user_data(event));
    auto *slider = static_cast<lv_obj_t *>(lv_event_get_target(event));
    if (!self || self->_exit_requested || !slider) {
        return;
    }

    const int value = lv_slider_get_value(slider);
    board_codec_volume_set(value, nullptr);
    lv_label_set_text_fmt(self->_volume_label, "%d%%", value);
}

void OpenFM::mute_event(lv_event_t *event)
{
    auto *self = static_cast<OpenFM *>(lv_event_get_user_data(event));
    if (!self || self->_exit_requested) return;
    self->_muted = !self->_muted;
    openfm_engine::set_muted(self->_muted);
    lv_label_set_text(self->_mute_label, self->_muted ? LV_SYMBOL_MUTE : LV_SYMBOL_VOLUME_MAX);
    lv_obj_set_style_text_color(self->_mute_label, lv_color_hex(self->_muted ? 0xFFA600 : 0x00FFFF), 0);
}
void OpenFM::playback_event(lv_event_t *event)
{
    auto *self = static_cast<OpenFM *>(lv_event_get_user_data(event));
    if (!self || self->_exit_requested) return;
    if (self->_paused || (!openfm_engine::is_running() && !self->_pending_channel_id)) {
        self->start_selected_station();
    } else {
        self->_paused = true;
        self->_pending_channel_id = 0;
        openfm_engine::stop();
        lv_label_set_text(self->_play_label, LV_SYMBOL_PLAY);
        lv_label_set_text(self->_status_label, "Pauza - wznowienie transmisji na zywo");
    }
}
void OpenFM::exit_event(lv_event_t *event)
{
    auto *self = static_cast<OpenFM *>(lv_event_get_user_data(event));
    if (self) self->request_exit();
}
void OpenFM::request_exit()
{
    if (_exit_requested) return;
    _exit_requested = true;
    _pending_channel_id = 0;
    openfm_engine::set_muted(true);
    openfm_engine::stop();
    if (_status_label) lv_label_set_text(_status_label, "Zamykanie OpenFM...");
    // The timer notifies Brookesia only after the worker releases I2S and PCNT.
}
void OpenFM::update_clock()
{
    if (!_clock_canvas) return;
    const time_t now = time(nullptr);
    char text[9] = "--:--:--";
    // Poland CET/CEST, independent of the factory CST-8 global timezone.
    if (now >= 1704067200) {
        struct tm utc{};
        if (gmtime_r(&now, &utc)) {
            // Last Sunday calculation using date and weekday, not local TZ.
            const int last = 31 - ((utc.tm_wday + 31 - utc.tm_mday) % 7);
            const bool passed = utc.tm_mday > last || (utc.tm_mday == last && utc.tm_hour >= 1);
            const bool summer = (utc.tm_mon > 2 && utc.tm_mon < 9) ||
                                (utc.tm_mon == 2 && passed) || (utc.tm_mon == 9 && !passed);
            const time_t local = now + (summer ? 7200 : 3600);
            struct tm tm_local{};
            if (gmtime_r(&local, &tm_local)) strftime(text, sizeof(text), "%H:%M:%S", &tm_local);
        }
    }
    if (strcmp(_clock_last, text) == 0) return;
    memcpy(_clock_last, text, sizeof(text));
    openfm_clock::draw(_clock_pixels, text);
    lv_obj_invalidate(_clock_canvas);
}
bool OpenFM::back() { request_exit(); return true; }
bool OpenFM::close()
{
    openfm_engine::stop();
    _pending_channel_id = 0;
    _clock_canvas = nullptr;
    _mute_label = nullptr;
    _play_label = nullptr;
    _status_label = nullptr;
    _artist_label = nullptr;
    _track_label = nullptr;
    _audio_info_label = nullptr;
    _segment_info_label = nullptr;
    _station_list = nullptr;
    _list_view = nullptr;
    _info_view = nullptr;
    _view_button_label = nullptr;
    _input_label = nullptr;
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
