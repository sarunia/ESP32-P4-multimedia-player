#include "SDAudioPlayer.hpp"
#include "SDAudioEngine.hpp"
#include "OpenFmEngine.hpp"
#include "board_storage.h"
#include <algorithm>
#include "board.h"
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <ctime>
#include "SDClockDigits.hpp"

#ifdef ESP_UTILS_LOG_TAG
#undef ESP_UTILS_LOG_TAG
#endif
#define ESP_UTILS_LOG_TAG "BS:SDAudioPlayer"
#include "esp_lib_utils.h"

#include "img_app_sdaudioplayer.hpp"

namespace esp_brookesia::apps {

SDAudioPlayer *SDAudioPlayer::_instance = nullptr;

SDAudioPlayer *SDAudioPlayer::requestInstance(bool use_status_bar, bool use_navigation_bar)
{
    if (_instance == nullptr) {
        _instance = new SDAudioPlayer(use_status_bar, use_navigation_bar);
    }
    return _instance;
}

SDAudioPlayer::SDAudioPlayer(bool use_status_bar, bool use_navigation_bar)
    : App("SDAudioPlayer", &img_app_sdaudioplayer, true, use_status_bar, use_navigation_bar)
{
}

bool SDAudioPlayer::init() { return true; }
bool SDAudioPlayer::deinit() { return close(); }
bool SDAudioPlayer::pause() { _pending=false; _auto_next=false; sd_engine::stop(); return true; }
bool SDAudioPlayer::resume() { return true; }

bool SDAudioPlayer::run() {
    _paused=false; _muted=false; _exit_requested=false; _pending=false; _auto_next=false; _have_track=false;
    _folder=0; _file=0; _browse_folder=0; _highlight=0; _view=View::Info; _number_len=0; _number[0]=0; _clock_last[0]=0;
    sd_engine::mute(false); _folders.clear();
    // Do not contend for I2S0. Radio is stopped before SD playback starts.
    if(openfm_engine::is_running()) openfm_engine::stop();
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
    _list_title=lv_label_create(_list_view);
    lv_obj_set_style_text_font(_list_title,&lv_font_montserrat_24,0);
    lv_obj_set_style_text_color(_list_title,lv_color_hex(0x00FF7B),0);
    auto label=[&](int y,const char *t,uint32_t color,const lv_font_t *font,bool scroll=false){
        auto *o=lv_label_create(_info_view);lv_obj_set_width(o,lv_pct(100));lv_obj_set_style_text_color(o,lv_color_hex(color),0);lv_obj_set_style_text_font(o,font,0);
        if(scroll)lv_label_set_long_mode(o,LV_LABEL_LONG_SCROLL_CIRCULAR);
        lv_label_set_text(o,t);lv_obj_align(o,LV_ALIGN_TOP_LEFT,0,y);return o;};
    auto *heading = label(0,"SD AUDIO PLAYER",0x00FF7B,&lv_font_montserrat_24);
    lv_obj_set_style_text_align(heading, LV_TEXT_ALIGN_CENTER, 0);

    auto make_indicator = [&](const char *caption, uint32_t color, lv_obj_t *&value, lv_obj_t *&total, int x) {
        auto *box = lv_obj_create(_info_view);
        lv_obj_set_size(box, 196, 34);
        lv_obj_align(box, LV_ALIGN_TOP_MID, x, 37);
        lv_obj_set_style_bg_color(box, lv_color_hex(0x0F2236), 0);
        lv_obj_set_style_border_color(box, lv_color_hex(0x1C7892), 0);
        lv_obj_set_style_border_width(box, 1, 0);
        lv_obj_set_style_radius(box, 10, 0);
        lv_obj_set_style_pad_all(box, 0, 0);
        lv_obj_clear_flag(box, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);

        auto *caption_bg = lv_obj_create(box);
        lv_obj_set_size(caption_bg, 74, lv_pct(100));
        lv_obj_set_style_bg_color(caption_bg, lv_color_hex(0x102B41), 0);
        lv_obj_set_style_border_width(caption_bg, 0, 0);
        lv_obj_set_style_radius(caption_bg, 10, 0);
        lv_obj_clear_flag(caption_bg, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);
        lv_obj_align(caption_bg, LV_ALIGN_LEFT_MID, 0, 0);

        auto *name = lv_label_create(caption_bg);
        lv_obj_set_style_text_font(name, &lv_font_montserrat_16, 0);
        lv_obj_set_style_text_color(name, lv_color_hex(color), 0);
        lv_label_set_text(name, caption);
        lv_obj_center(name);

        value = lv_label_create(box);
        lv_obj_set_style_text_font(value, &lv_font_montserrat_26, 0);
        lv_obj_set_style_text_color(value, lv_color_hex(color), 0);
        lv_obj_set_width(value, 52);
        lv_obj_set_style_text_align(value, LV_TEXT_ALIGN_CENTER, 0);
        lv_label_set_text(value, "--");
        lv_obj_align(value, LV_ALIGN_LEFT_MID, 75, 0);

        total = lv_label_create(box);
        lv_obj_set_style_text_font(total, &lv_font_montserrat_16, 0);
        lv_obj_set_style_text_color(total, lv_color_hex(0xA0B4C5), 0);
        lv_obj_set_width(total, 56);
        lv_obj_set_style_text_align(total, LV_TEXT_ALIGN_CENTER, 0);
        lv_label_set_text(total, "/ --");
        lv_obj_align(total, LV_ALIGN_RIGHT_MID, -2, 0);
    };
    make_indicator("PLIK", 0x00FFFF, _file_pos_label, _file_total_label, -103);
    make_indicator("FOLDER", 0xFF69B4, _folder_pos_label, _folder_total_label, 103);

    label(72,"WYKONAWCA",0x00FFFF,&lv_font_montserrat_16);
    _artist=label(91,"-",0xC4FF00,&lv_font_montserrat_24,true);
    label(126,"TYTUL UTWORU",0x00FFFF,&lv_font_montserrat_16);
    _track=label(145,"-",0xC4FF00,&lv_font_montserrat_24,true);
    label(180,"ALBUM",0x00FFFF,&lv_font_montserrat_16);
    _album=label(199,"-",0xC4FF00,&lv_font_montserrat_24,true);
    _year=label(234,"ROK: -- | FORMAT: --",0x00FFFF,&lv_font_montserrat_16,true);
    label(260,"FOLDER",0x00FFFF,&lv_font_montserrat_16);
    _folder_label=label(279,"-",0xFFFFFF,&lv_font_montserrat_16,true);
    label(303,"PLIK",0x00FFFF,&lv_font_montserrat_16);
    _file_label=label(322,"-",0xFFFFFF,&lv_font_montserrat_16,true);
    _audio_info=label(346,"-- kb/s | -- Hz | -- bit",0xFF00FF,&lv_font_montserrat_22,true);
    _status_label=label(376,"Montowanie karty SD...",0xFFA600,&lv_font_montserrat_22,true);
    // Current and total track time: align with the two ends of the progress bar.
    _time_label = lv_label_create(_info_view);
    lv_obj_set_style_text_color(_time_label, lv_color_hex(0xFFD700), 0);
    lv_obj_set_style_text_font(_time_label, &lv_font_montserrat_26, 0);
    lv_label_set_text(_time_label, "00:00");
    lv_obj_align(_time_label, LV_ALIGN_BOTTOM_LEFT, 0, -112);

    _total_time_label = lv_label_create(_info_view);
    lv_obj_set_style_text_color(_total_time_label, lv_color_hex(0xFFD700), 0);
    lv_obj_set_style_text_font(_total_time_label, &lv_font_montserrat_26, 0);
    lv_label_set_text(_total_time_label, "--:--");
    lv_obj_align(_total_time_label, LV_ALIGN_BOTTOM_RIGHT, 0, -112);

    _progress=lv_bar_create(_info_view);lv_obj_set_size(_progress,lv_pct(100),8);lv_bar_set_range(_progress,0,1000);lv_obj_set_style_bg_color(_progress,lv_color_hex(0xFFD700),LV_PART_INDICATOR);lv_obj_align(_progress,LV_ALIGN_BOTTOM_MID,0,-94);

    // Compact volume row. Keep the existing slider style and system volume.
    _volume_slider = lv_slider_create(_info_view);
    lv_obj_set_width(_volume_slider, lv_pct(58));
    lv_obj_align(_volume_slider, LV_ALIGN_BOTTOM_LEFT, 8, -30);

    _volume_label = lv_label_create(_info_view);
    lv_obj_set_style_text_color(_volume_label, lv_color_hex(0x9CFF29), 0);
    lv_obj_set_style_text_font(_volume_label, &lv_font_montserrat_16, 0);
    lv_obj_set_width(_volume_label, lv_pct(36));
    lv_obj_set_style_text_align(_volume_label, LV_TEXT_ALIGN_RIGHT, 0);
    lv_label_set_text(_volume_label, "GLOSNOSC 0%");
    lv_obj_align(_volume_label, LV_ALIGN_BOTTOM_RIGHT, 0, -30);
    lv_obj_update_layout(_info_view);
    // Match vertical centers, regardless of the theme's slider height.
    lv_obj_align(_volume_label, LV_ALIGN_BOTTOM_RIGHT, 0,
                 -30 + (lv_obj_get_height(_volume_label) - lv_obj_get_height(_volume_slider)) / 2);

    lv_slider_set_range(_volume_slider, 0, 100);

    int volume = board_codec_volume_get();
    if (volume < 0) {
        volume = 0;
    }
    if (volume > 100) {
        volume = 100;
    }
    lv_slider_set_value(_volume_slider, volume, LV_ANIM_OFF);
    lv_label_set_text_fmt(_volume_label, "GLOSNOSC %d%%", volume);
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
    _caption = lv_label_create(right);
    lv_label_set_text(_caption, "WYBOR FOLDERU");
    lv_obj_set_style_text_color(_caption, lv_color_hex(0xFFFF00), 0);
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
    lv_obj_add_flag(_station_list, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_SCROLL_MOMENTUM | LV_OBJ_FLAG_SCROLL_ELASTIC);
    lv_obj_set_style_bg_color(_station_list, lv_color_hex(0x071426), 0);
    lv_obj_set_style_border_width(_station_list, 0, 0);
    lv_obj_set_style_pad_all(_station_list, 3, 0);
    lv_obj_set_style_pad_row(_station_list, 2, 0);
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
    lv_obj_t *play_button = control(LV_SYMBOL_PLAY, playback_event, &_play_label);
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
    lv_label_set_text(_view_button_label, "LISTA FOLDEROW");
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
    _status_timer=lv_timer_create(status_timer_cb,250,this);
    // Scan after the UI has been created; bounded recursive enumeration, no writes to SD.
    if(board_sdcard_mount()==ESP_OK){_folders=sd_catalog::scan(BOARD_SD_MOUNT_POINT);if(!_folders.empty()){lv_label_set_text(_status_label,"Wybierz folder i plik");show_view(View::Folders);highlight(0);}else lv_label_set_text(_status_label,"Brak plikow MP3/FLAC/WAV/AAC");}
    else lv_label_set_text(_status_label,"Brak karty SD / blad montowania");
    refresh_caption();return true;
}

// Normalize display strings only; paths passed to fopen/stat are untouched.
static std::string display_text(std::string text)
{
    static const char *from[] = {"ą","ć","ę","ł","ń","ó","ś","ź","ż","Ą","Ć","Ę","Ł","Ń","Ó","Ś","Ź","Ż"};
    static const char to[] = "acelnoszzACELNOSZZ";
    for (size_t i=0;i<sizeof(from)/sizeof(from[0]);++i) {
        size_t pos=0;
        while ((pos=text.find(from[i],pos))!=std::string::npos) {
            text.replace(pos,strlen(from[i]),1,to[i]);
            ++pos;
        }
    }
    // Also handle decomposed Unicode combining accents.
    for (const char *mark : {"\xCC\x81","\xCC\x87","\xCC\xA8"}) {
        size_t pos=0;
        while ((pos=text.find(mark,pos))!=std::string::npos) text.erase(pos,2);
    }
    return text;
}
static std::string folder_display(const std::string &path)
{
    const std::string root=BOARD_SD_MOUNT_POINT;
    if(path==root)return "(katalog glowny)";
    if(path.compare(0,root.size()+1,root+"/")==0)return path.substr(root.size()+1);
    return path;
}
static void set_text(lv_obj_t *label,const std::string &text){if(!label)return;const auto visible=display_text(text);if(visible!=lv_label_get_text(label))lv_label_set_text(label,visible.c_str());}
size_t SDAudioPlayer::count() const {if(_view==View::Folders)return _folders.size();size_t f=_view==View::Files?_browse_folder:_folder;return f<_folders.size()?_folders[f].files.size():0;}
void SDAudioPlayer::refresh_caption(){char b[100];snprintf(b,sizeof(b),"WYBOR %s | 1-%u",_view==View::Folders?"FOLDERU":"PLIKU",(unsigned)count());set_text(_caption,b);}
void SDAudioPlayer::show_view(View view){_view=view;_number_len=0;_number[0]=0;lv_obj_set_style_text_color(_input_label,lv_color_hex(0x00FFFF),0);refresh_caption();if(view==View::Info){lv_obj_add_flag(_list_view,LV_OBJ_FLAG_HIDDEN);lv_obj_clear_flag(_info_view,LV_OBJ_FLAG_HIDDEN);set_text(_view_button_label,"LISTA FOLDEROW");set_text(_input_label,_folders.empty()?"-":std::to_string(_file+1));return;}
 lv_obj_add_flag(_info_view,LV_OBJ_FLAG_HIDDEN);lv_obj_clear_flag(_list_view,LV_OBJ_FLAG_HIDDEN);set_text(_view_button_label,"ODTWARZANIE / INFO");set_text(_list_title,(view==View::Folders?std::string("SD | LISTA FOLDEROW "):std::string("SD | LISTA PLIKOW "))+std::to_string(count()));_highlight=view==View::Folders?_folder:(_browse_folder==_folder?_file:0);if(_highlight>=count())_highlight=0;render_rows();highlight(_highlight);}
void SDAudioPlayer::render_rows()
{
    lv_obj_clean(_station_list);
    lv_obj_scroll_to_y(_station_list, 0, LV_ANIM_OFF);
    lv_obj_update_layout(_station_list);
    // Row padding is 5 px on each side; preserve the original 58 px number column.
    const int32_t name_width = std::max<int32_t>(1, lv_obj_get_content_width(_station_list) - 70);
    const size_t total = count();
    for (size_t i = 0; i < total; ++i) {
        auto *row = lv_button_create(_station_list);
        lv_obj_set_size(row, lv_pct(100), 38);
        lv_obj_set_style_radius(row, 5, 0);
        lv_obj_set_style_bg_color(row, lv_color_hex(0x183A58), 0);
        lv_obj_set_style_pad_all(row, 5, 0);
        lv_obj_add_event_cb(row, station_row_event, LV_EVENT_CLICKED, this);
        lv_obj_clear_flag(row, LV_OBJ_FLAG_SCROLLABLE);
        auto *num = lv_label_create(row);
        lv_obj_set_style_text_font(num, &lv_font_montserrat_16, 0);
        lv_obj_set_style_text_color(num, lv_color_hex(0x00FFFF), 0);
        lv_label_set_text_fmt(num, "%03u", static_cast<unsigned>(i + 1));
        lv_obj_align(num, LV_ALIGN_LEFT_MID, 0, 0);
        auto *lab = lv_label_create(row);
        lv_obj_set_width(lab, name_width);
        lv_obj_set_style_text_font(lab, &lv_font_montserrat_16, 0);
        lv_obj_set_style_text_color(lab, lv_color_hex(0xFFFFFF), 0);
        lv_label_set_long_mode(lab, LV_LABEL_LONG_SCROLL_CIRCULAR);
        const auto &path = _view == View::Folders ? _folders[i].path : _folders[_browse_folder].files[i];
        set_text(lab, _view == View::Folders ? folder_display(path) : sd_catalog::name(path));
        lv_obj_align(lab, LV_ALIGN_LEFT_MID, 58, 0);
    }
    lv_obj_update_layout(_station_list);
}
void SDAudioPlayer::highlight(size_t i)
{
    if (!count()) {
        set_text(_input_label, "-");
        return;
    }
    auto *old = lv_obj_get_child(_station_list, static_cast<int32_t>(_highlight));
    if (old) {
        lv_obj_set_style_bg_color(old, lv_color_hex(0x183A58), 0);
    }
    _highlight = std::min(i, count() - 1);
    auto *row = lv_obj_get_child(_station_list, static_cast<int32_t>(_highlight));
    if (row) {
        lv_obj_set_style_bg_color(row, lv_color_hex(0x087FAF), 0);
        if (_view != View::Info) {
            lv_obj_scroll_to_view(row, LV_ANIM_OFF);
        }
    }
    set_text(_input_label, std::to_string(_highlight + 1));
}
void SDAudioPlayer::start_file(size_t f,size_t n){if(f>=_folders.size()||n>=_folders[f].files.size())return;_folder=f;_file=n;_have_track=true;_pending=true;_auto_next=true;_paused=false;sd_engine::stop();if(openfm_engine::is_running())openfm_engine::stop();set_text(_status_label,"Otwieranie pliku...");set_text(_play_label,LV_SYMBOL_PAUSE);set_text(_artist,"-");set_text(_track,"-");set_text(_album,"-");set_text(_year,"ROK: -- | FORMAT: "+sd_catalog::extension(_folders[f].files[n]));set_text(_file_label,sd_catalog::name(_folders[f].files[n]));set_text(_folder_label,folder_display(_folders[f].path));char s[32];snprintf(s,sizeof(s),"%u",(unsigned)n+1);set_text(_file_pos_label,s);snprintf(s,sizeof(s),"/ %u",(unsigned)_folders[f].files.size());set_text(_file_total_label,s);snprintf(s,sizeof(s),"%u",(unsigned)f+1);set_text(_folder_pos_label,s);snprintf(s,sizeof(s),"/ %u",(unsigned)_folders.size());set_text(_folder_total_label,s);set_text(_audio_info,"-- kb/s | -- Hz | -- bit");set_text(_time_label,"00:00");set_text(_total_time_label,"--:--");lv_bar_set_value(_progress,0,LV_ANIM_OFF);show_view(View::Info);}
void SDAudioPlayer::next(int step){if(_folders.empty())return;size_t f=_folder,n=_file;if(step>0){if(++n>=_folders[f].files.size()){if(f+1>=_folders.size()){_auto_next=false;return;}++f;n=0;}}else if(n>0)--n;else if(f>0){--f;n=_folders[f].files.size()-1;}start_file(f,n);}
void SDAudioPlayer::commit(){if(!count())return;if(_number_len){unsigned n=atoi(_number);if(!n||n>count())return;_highlight=n-1;}if(_view==View::Folders){_browse_folder=_highlight;show_view(View::Files);}else if(_view==View::Files){start_file(_browse_folder,_highlight);}else start_file(_folder,_file);}
void SDAudioPlayer::append_digit(char d){if(_view==View::Info){_browse_folder=_folder;show_view(View::Files);}if(_number_len>=4)_number_len=0;_number[_number_len++]=d;_number[_number_len]=0;unsigned n=atoi(_number);if(n&&n<=count())highlight(n-1);set_text(_input_label,_number);lv_obj_set_style_text_color(_input_label,lv_color_hex(n&&n<=count()?0x00FFFF:0xFF5050),0);}
void SDAudioPlayer::view_event(lv_event_t *e){auto*s=static_cast<SDAudioPlayer*>(lv_event_get_user_data(e));if(!s||s->_exit_requested)return;if(s->_view==View::Info)s->show_view(View::Folders);else s->show_view(View::Info);}
void SDAudioPlayer::station_row_event(lv_event_t*e){auto*s=static_cast<SDAudioPlayer*>(lv_event_get_user_data(e));if(!s||s->_exit_requested)return;auto *r=static_cast<lv_obj_t*>(lv_event_get_current_target(e));s->_number_len=0;s->_number[0]=0;lv_obj_set_style_text_color(s->_input_label,lv_color_hex(0x00FFFF),0);s->highlight(lv_obj_get_index(r));}
void SDAudioPlayer::keypad_event(lv_event_t*e){auto*s=static_cast<SDAudioPlayer*>(lv_event_get_user_data(e));if(!s||s->_exit_requested)return;auto *m=static_cast<lv_obj_t*>(lv_event_get_target(e));auto*t=lv_buttonmatrix_get_button_text(m,lv_buttonmatrix_get_selected_button(m));if(!t)return;if(!strcmp(t,"OK")){s->commit();return;}if(t[0]>='0'&&t[0]<='9'&&!t[1]){s->append_digit(t[0]);return;}s->_number_len=0;s->_number[0]=0;lv_obj_set_style_text_color(s->_input_label,lv_color_hex(0x00FFFF),0);if(!strcmp(t,"C")){s->show_view(View::Info);return;}if(!strcmp(t,LV_SYMBOL_LEFT)){s->next(-1);return;}if(!strcmp(t,LV_SYMBOL_RIGHT)){s->next(1);return;}bool up=!strcmp(t,LV_SYMBOL_UP),down=!strcmp(t,LV_SYMBOL_DOWN);if(!up&&!down)return;if(s->_view==View::Info){s->_browse_folder=s->_folder;s->show_view(View::Files);}auto n=s->count();if(n)s->highlight((s->_highlight+(up?n-1:1))%n);}
void SDAudioPlayer::volume_event(lv_event_t *e){auto*s=static_cast<SDAudioPlayer*>(lv_event_get_user_data(e));if(!s||s->_exit_requested)return;int v=lv_slider_get_value(s->_volume_slider);board_codec_volume_set(v,nullptr);lv_label_set_text_fmt(s->_volume_label,"GLOSNOSC %d%%",v);}
void SDAudioPlayer::mute_event(lv_event_t*e){auto*s=static_cast<SDAudioPlayer*>(lv_event_get_user_data(e));if(!s||s->_exit_requested)return;s->_muted=!s->_muted;sd_engine::mute(s->_muted);set_text(s->_mute_label,s->_muted?LV_SYMBOL_MUTE:LV_SYMBOL_VOLUME_MAX);lv_obj_set_style_text_color(s->_mute_label,lv_color_hex(s->_muted?0xFFA600:0x00FFFF),0);}
void SDAudioPlayer::playback_event(lv_event_t*e){auto*s=static_cast<SDAudioPlayer*>(lv_event_get_user_data(e));if(!s||s->_exit_requested||s->_folders.empty())return;if(s->_pending||sd_engine::running()){s->_paused=!s->_paused;sd_engine::pause(s->_paused);set_text(s->_play_label,s->_paused?LV_SYMBOL_PLAY:LV_SYMBOL_PAUSE);}else s->start_file(s->_folder,s->_file);}
void SDAudioPlayer::exit_event(lv_event_t*e){auto*s=static_cast<SDAudioPlayer*>(lv_event_get_user_data(e));if(s)s->request_exit();}
void SDAudioPlayer::request_exit(){_exit_requested=true;_pending=false;_auto_next=false;sd_engine::stop();set_text(_status_label,"Zamykanie playera...");}
static std::string time_string(uint64_t ms){char t[32];uint64_t sec=ms/1000;if(sec>=3600)snprintf(t,sizeof(t),"%llu:%02llu:%02llu",(unsigned long long)(sec/3600),(unsigned long long)(sec/60%60),(unsigned long long)(sec%60));else snprintf(t,sizeof(t),"%02llu:%02llu",(unsigned long long)(sec/60),(unsigned long long)(sec%60));return t;}
void SDAudioPlayer::status_timer_cb(lv_timer_t*t){auto*s=static_cast<SDAudioPlayer*>(lv_timer_get_user_data(t));if(!s)return;s->update_clock();if(s->_exit_requested){if(!sd_engine::running())s->notifyCoreClosed();return;}int vol=std::max(0,std::min(100,board_codec_volume_get()));if(lv_slider_get_value(s->_volume_slider)!=vol){lv_slider_set_value(s->_volume_slider,vol,LV_ANIM_OFF);lv_label_set_text_fmt(s->_volume_label,"GLOSNOSC %d%%",vol);}if(s->_pending){if(!sd_engine::running()&&!openfm_engine::is_running()&&!s->_paused){s->_pending=false;if(!sd_engine::start(s->_folders[s->_folder].files[s->_file])){s->_auto_next=false;set_text(s->_status_label,"Nie mozna uruchomic odtwarzacza");}}return;}auto info=sd_engine::info();if(s->_folders.empty()||!s->_have_track)return;
 if(info.state==sd_engine::State::Ended&&!sd_engine::running()&&s->_auto_next){s->_auto_next=false;s->next(1);if(s->_pending)return;}
 if(info.state==sd_engine::State::Idle||info.state==sd_engine::State::Stopped){set_text(s->_play_label,LV_SYMBOL_PLAY);return;}
 set_text(s->_artist,info.tags.artist.empty()?"-":info.tags.artist);set_text(s->_track,info.tags.title.empty()?sd_catalog::name(s->_folders[s->_folder].files[s->_file]):info.tags.title);set_text(s->_album,info.tags.album.empty()?"-":info.tags.album);set_text(s->_year,"ROK: "+(info.tags.year.empty()?"--":info.tags.year)+" | FORMAT: "+sd_catalog::extension(s->_folders[s->_folder].files[s->_file]));char b[128];if(info.rate){char br[24];if(info.bitrate)snprintf(br,sizeof(br),"%u",(unsigned)((info.bitrate+500)/1000));else snprintf(br,sizeof(br),"--");snprintf(b,sizeof(b),"%s kb/s | %u Hz | %u bit | %s",br,(unsigned)info.rate,(unsigned)info.bits,info.channels==2?"Stereo":"Mono");set_text(s->_audio_info,b);}uint64_t duration=info.tags.duration_ms;if(info.state==sd_engine::State::Ended)duration=info.elapsed_ms;set_text(s->_time_label,time_string(info.elapsed_ms));set_text(s->_total_time_label,duration?time_string(duration):"--:--");lv_bar_set_value(s->_progress,duration?std::min<uint64_t>(1000,info.elapsed_ms*1000/duration):0,LV_ANIM_OFF);
 const char*status=info.state==sd_engine::State::Paused?"Pauza":info.state==sd_engine::State::Playing?"Odtwarzanie z karty SD":info.state==sd_engine::State::Opening?"Otwieranie pliku...":info.state==sd_engine::State::Ended?"Koniec odtwarzania":"Blad";set_text(s->_status_label,info.state==sd_engine::State::Error?info.error:status);set_text(s->_play_label,sd_engine::running()&&!s->_paused?LV_SYMBOL_PAUSE:LV_SYMBOL_PLAY);
}
void SDAudioPlayer::update_clock()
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
    sd_clock::draw(_clock_pixels, text);
    lv_obj_invalidate(_clock_canvas);
}
bool SDAudioPlayer::back(){request_exit();return true;}
bool SDAudioPlayer::close(){sd_engine::stop();_pending=false;_auto_next=false;if(_status_timer){lv_timer_delete(_status_timer);_status_timer=nullptr;}_clock_canvas=nullptr;return true;}
ESP_UTILS_REGISTER_PLUGIN_WITH_CONSTRUCTOR(systems::base::App, SDAudioPlayer, "SDAudioPlayer", [](){return std::shared_ptr<SDAudioPlayer>(SDAudioPlayer::requestInstance(), [](SDAudioPlayer*){});})
} // namespace esp_brookesia::apps
