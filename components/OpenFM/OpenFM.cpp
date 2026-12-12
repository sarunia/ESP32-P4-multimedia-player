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
#include "OpenFmArtwork.hpp"
#include "esp_timer.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include <algorithm>
#include <cstdarg>
#include <cmath>
#include <string>

#ifdef ESP_UTILS_LOG_TAG
#undef ESP_UTILS_LOG_TAG
#endif
#define ESP_UTILS_LOG_TAG "BS:OpenFM"
#include "esp_lib_utils.h"

#include "img_app_openfm.hpp"

namespace esp_brookesia::apps {
namespace {
constexpr uint32_t BG=0x071426, PANEL=0x10243B, CYAN=0x00FFFF, GREEN=0x00FF7B,
    GOLD=0xFFD700, RED=0xFF5050, GRAY=0xB0C4DE, LIME=0x9CFF29, ORANGE=0xFFA600, PINK=0xFF69B4;
constexpr int METER_W=500, METER_H=37;
// Relative display: 0 dB = -10 dBFS, +10 dB = digital full scale.
constexpr float METER_MIN_DB=-40.0f, METER_MAX_DB=10.0f, METER_OFFSET_DB=10.0f;
constexpr int METER_SEGMENTS=40, METER_PITCH=12;
int meter_segments(float db){return std::max(0,std::min(METER_SEGMENTS,(int)std::ceil((db-METER_MIN_DB)*METER_SEGMENTS/(METER_MAX_DB-METER_MIN_DB))));}
void set_text(lv_obj_t *o,const char *s){if(o && strcmp(lv_label_get_text(o),s)!=0)lv_label_set_text(o,s);}
void setf(lv_obj_t *o,const char *fmt,...){char b[384];va_list args;va_start(args,fmt);vsnprintf(b,sizeof(b),fmt,args);va_end(args);set_text(o,b);}
void clock_string(char (&b)[24],uint64_t seconds){snprintf(b,sizeof(b),"%02llu:%02llu:%02llu",(unsigned long long)(seconds/3600),(unsigned long long)((seconds/60)%60),(unsigned long long)(seconds%60));}
void short_time(char (&b)[24],uint64_t seconds){snprintf(b,sizeof(b),"%02llu:%02llu",(unsigned long long)(seconds/60),(unsigned long long)(seconds%60));}
const char *errors_color(uint32_t n){return n==0?"00FF7B":n==1?"FFD700":n<5?"FFA600":"FF5050";}
const char *resource_color(uint32_t n,uint32_t a,uint32_t b,uint32_t c){return n>=a?"00FF7B":n>=b?"FFD700":n>=c?"FFA600":"FF5050";}
const char *rssi_color(int db){return db>=-60?"00FF7B":db>=-70?"FFD700":db>=-80?"FFA600":"FF5050";}
const char *ratio_color(uint32_t n){return n<25?"00FF7B":n<50?"FFD700":n<100?"FFA600":"FF5050";}
const char *status_name(openfm_engine::State state,bool paused,bool pending,bool valid){
    if(paused)return "PAUSE";
    if(!valid)return "NO ID";
    if(pending)return "WAIT";
    switch(state){case openfm_engine::State::PLAYING:return "LIVE";case openfm_engine::State::CONNECTING:return "BUFFER";case openfm_engine::State::ERROR:return "ERROR";case openfm_engine::State::STOPPING:return "WAIT";default:return "STOP";}
}
uint32_t status_color(const char *s){return strcmp(s,"LIVE")==0?GREEN:strcmp(s,"ERROR")==0||strcmp(s,"NO ID")==0?RED:strcmp(s,"STOP")==0?GRAY:GOLD;}
void plain(lv_obj_t *o){lv_obj_remove_style_all(o);lv_obj_clear_flag(o,LV_OBJ_FLAG_SCROLLABLE);}
uint16_t rgb565(uint32_t c){return static_cast<uint16_t>(((c>>8)&0xf800)|((c>>5)&0x07e0)|((c>>3)&0x001f));}
void fmt_optional(char *b,size_t n,uint64_t value,bool valid){if(valid)snprintf(b,n,"%llu",(unsigned long long)value);else snprintf(b,n,"--");}
}


OpenFM *OpenFM::_instance = nullptr;

OpenFM *OpenFM::requestInstance(bool use_status_bar, bool use_navigation_bar)
{
    if (_instance == nullptr) {
        _instance = new OpenFM(use_status_bar, use_navigation_bar);
    }
    return _instance;
}

OpenFM::OpenFM(bool use_status_bar, bool use_navigation_bar)
    : App("OpenFM", &img_app_openfm, true, use_status_bar, use_navigation_bar)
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
    _ram_min=_dma_min=UINT32_MAX; _mem_sample_us=_log_sample_us=0;
    _rssi_valid=false;_ram=_dma=_largest_dma=_psram=0;
    openfm_artwork::reset_diagnostics();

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
    _diag_view = make_view();
    lv_obj_add_flag(_diag_view, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(_list_view, LV_OBJ_FLAG_HIDDEN);
    lv_obj_set_flex_flow(_list_view, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(_list_view, 6, 0);
    lv_obj_t *list_title = lv_label_create(_list_view);
    lv_label_set_text(list_title, "OpenFM | LISTA STACJI");
    lv_obj_set_style_text_font(list_title, &lv_font_montserrat_24, 0);
    lv_obj_set_style_text_color(list_title, lv_color_hex(0x00FF7B), 0);


    create_info_view();
    create_diag_view();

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
    lv_obj_update_layout(root);
    _diag_button=lv_button_create(right);
    lv_obj_add_flag(_diag_button,LV_OBJ_FLAG_IGNORE_LAYOUT);
    lv_obj_set_size(_diag_button,lv_obj_get_width(view_button),lv_obj_get_height(view_button));
    // Independent overlay: original keypad, controls and footer remain untouched.
    lv_obj_align(_diag_button,LV_ALIGN_BOTTOM_LEFT,0,-54);
    lv_obj_set_style_pad_all(_diag_button,2,0);
    lv_obj_set_style_bg_color(_diag_button,lv_color_hex(0x183A58),0);
    lv_obj_set_style_border_color(_diag_button,lv_color_hex(0x28799A),0);
    lv_obj_set_style_border_width(_diag_button,1,0);
    auto *diag_label=lv_label_create(_diag_button);
    lv_label_set_text(diag_label,"DIAGNOSTYKA");
    lv_obj_set_style_text_color(diag_label,lv_color_hex(GOLD),0);
    lv_obj_set_style_text_font(diag_label,&lv_font_montserrat_16,0);
    lv_obj_center(diag_label);
    lv_obj_add_event_cb(_diag_button,diagnostics_event,LV_EVENT_CLICKED,this);
    lv_obj_update_layout(root);
    // Volume stays at bottom on the physical LCD. On a shorter viewport, info may scroll.
    if(lv_obj_get_height(_info_view)<539){lv_obj_add_flag(_info_view,LV_OBJ_FLAG_SCROLLABLE);lv_obj_set_scroll_dir(_info_view,LV_DIR_VER);}
    update_clock();
    highlight_station(0);
    refresh_station();
    _status_timer = lv_timer_create(status_timer_cb, 500, this);
    _meter_timer = lv_timer_create(meter_timer_cb, 50, this);
    start_selected_station();
    ESP_UTILS_LOGI("OpenFM UI ready; starting selected station through native HLS/AAC engine");
    return true;
}

lv_obj_t *OpenFM::make_label(lv_obj_t *parent,int x,int y,const char *text,uint32_t color,const lv_font_t *font,bool wide)
{
    auto *o=lv_label_create(parent);
    lv_obj_set_style_text_font(o,font,0);
    lv_obj_set_style_text_color(o,lv_color_hex(color),0);
    if(wide){lv_obj_set_width(o,lv_pct(100));lv_label_set_long_mode(o,LV_LABEL_LONG_CLIP);}
    lv_label_set_text(o,text);
    lv_obj_align(o,LV_ALIGN_TOP_LEFT,x,y);
    return o;
}
lv_obj_t *OpenFM::make_buffer(lv_obj_t *parent,int y,lv_obj_t **blocks,lv_obj_t **value)
{
    auto *row=lv_obj_create(parent);plain(row);lv_obj_set_size(row,lv_pct(100),20);
    lv_obj_align(row,LV_ALIGN_TOP_LEFT,0,y);
    lv_obj_set_flex_flow(row,LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(row,LV_FLEX_ALIGN_START,LV_FLEX_ALIGN_CENTER,LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(row,6,0);
    make_label(row,0,0,"BUF:",CYAN,&lv_font_montserrat_16,false);
    auto *bar=lv_obj_create(row);plain(bar);lv_obj_set_size(bar,92,12);
    lv_obj_set_flex_flow(bar,LV_FLEX_FLOW_ROW);lv_obj_set_style_pad_column(bar,4,0);
    for(int i=0;i<4;++i){
        blocks[i]=lv_obj_create(bar);plain(blocks[i]);lv_obj_set_size(blocks[i],20,12);
        lv_obj_set_style_bg_opa(blocks[i],LV_OPA_COVER,0);lv_obj_set_style_bg_color(blocks[i],lv_color_hex(0x253D52),0);
        lv_obj_set_style_radius(blocks[i],2,0);
    }
    *value=make_label(row,0,0,"--/4 | RES: -- s",GRAY,&lv_font_montserrat_16,false);
    lv_label_set_recolor(*value,true);
    return row;
}
void OpenFM::create_info_view()
{
    auto *v=_info_view;
    make_label(v,0,0,"OpenFM | INTERNET RADIO",GREEN,&lv_font_montserrat_24);
    auto *cards=lv_obj_create(v);plain(cards);lv_obj_set_size(cards,lv_pct(100),54);
    lv_obj_align(cards,LV_ALIGN_TOP_LEFT,0,34);lv_obj_set_flex_flow(cards,LV_FLEX_FLOW_ROW);lv_obj_set_style_pad_column(cards,6,0);
    auto card=[&](const char *name,uint32_t caption,uint32_t color,lv_obj_t **value){
        auto *o=lv_obj_create(cards);plain(o);lv_obj_set_size(o,0,54);lv_obj_set_flex_grow(o,1);
        lv_obj_set_style_bg_color(o,lv_color_hex(BG),0);lv_obj_set_style_bg_opa(o,LV_OPA_COVER,0);
        lv_obj_set_style_radius(o,7,0);lv_obj_set_style_border_width(o,1,0);lv_obj_set_style_border_color(o,lv_color_hex(0x28799A),0);
        lv_obj_set_style_pad_all(o,3,0);
        make_label(o,0,0,name,caption,&lv_font_montserrat_16);
        *value=make_label(o,0,20,"--",color,&lv_font_montserrat_26);
        return o;
    };
    auto *station_card=card("STACJA",CYAN,CYAN,&_station_pos);
    lv_obj_set_width(_station_pos,lv_pct(55));
    auto *total=make_label(station_card,0,25,"/ 200",0xA0B4C5,&lv_font_montserrat_16,false);lv_obj_align(total,LV_ALIGN_TOP_RIGHT,0,25);
    card("IDENTYFIKATOR",PINK,RED,&_id_label);card("STATUS",GREEN,GREEN,&_live_label);
    _station_label=make_label(v,0,93,"-",GOLD,&lv_font_montserrat_32);
    lv_label_set_long_mode(_station_label,LV_LABEL_LONG_SCROLL_CIRCULAR);
    auto *meta_row=lv_obj_create(v);plain(meta_row);lv_obj_set_size(meta_row,lv_pct(100),128);
    lv_obj_align(meta_row,LV_ALIGN_TOP_LEFT,0,135);lv_obj_set_flex_flow(meta_row,LV_FLEX_FLOW_ROW);lv_obj_set_style_pad_column(meta_row,10,0);
    auto *art=lv_obj_create(meta_row);plain(art);lv_obj_set_size(art,128,128);
    lv_obj_set_style_bg_color(art,lv_color_hex(BG),0);lv_obj_set_style_bg_opa(art,LV_OPA_COVER,0);
    lv_obj_set_style_border_width(art,1,0);lv_obj_set_style_border_color(art,lv_color_hex(0x426179),0);
    _art_icon=lv_image_create(art);lv_image_set_src(_art_icon,&img_app_openfm);lv_obj_center(_art_icon);
    _art_canvas=nullptr;_art_pixels=static_cast<uint16_t*>(heap_caps_malloc(128*128*2,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT));
    if(_art_pixels){
        _art_canvas=lv_canvas_create(art);lv_canvas_set_buffer(_art_canvas,_art_pixels,128,128,LV_COLOR_FORMAT_RGB565);lv_obj_center(_art_canvas);
        lv_obj_add_flag(_art_canvas,LV_OBJ_FLAG_HIDDEN);lv_obj_clear_flag(_art_canvas,LV_OBJ_FLAG_CLICKABLE);
        lv_obj_add_event_cb(_art_canvas,[](lv_event_t *e){free(lv_event_get_user_data(e));},LV_EVENT_DELETE,_art_pixels);
    }else ESP_UTILS_LOGI("OpenFM artwork canvas allocation failed");
    auto *meta=lv_obj_create(meta_row);plain(meta);lv_obj_set_size(meta,0,128);lv_obj_set_flex_grow(meta,1);
    make_label(meta,0,0,"WYKONAWCA",CYAN,&lv_font_montserrat_16);
    _artist_label=make_label(meta,0,20,"-",0xffffff,&lv_font_montserrat_24);lv_label_set_long_mode(_artist_label,LV_LABEL_LONG_SCROLL_CIRCULAR);
    make_label(meta,0,53,"TYTUL UTWORU",CYAN,&lv_font_montserrat_16);
    _track_label=make_label(meta,0,73,"-",0xffffff,&lv_font_montserrat_24);lv_label_set_long_mode(_track_label,LV_LABEL_LONG_SCROLL_CIRCULAR);
    _track_time=make_label(meta,0,107,"UTWOR: -- | ID3: --",GRAY,&lv_font_montserrat_16);lv_label_set_recolor(_track_time,true);
    _audio_info_label=make_label(v,0,268,"AAC | TS: -- | -- Hz | -- bit",RED,&lv_font_montserrat_22);
    _status_label=make_label(v,0,297,"Laczenie z OpenFM...",ORANGE,&lv_font_montserrat_16);lv_label_set_recolor(_status_label,true);
    make_buffer(v,318,_main_blocks,&_main_buf);
    _segment_info_label=make_label(v,0,340,"SEG: -- | -- B | SEQ: --",GRAY,&lv_font_montserrat_16);
    _download_line=make_label(v,0,362,"DL: -- | AVG: -- | RX: --",GRAY,&lv_font_montserrat_16);lv_label_set_recolor(_download_line,true);
    _session_line=make_label(v,0,384,"SESJA: -- | ERR: -- | GAP: -- | REC: --",GRAY,&lv_font_montserrat_16);lv_label_set_recolor(_session_line,true);
    _memory_line=make_label(v,0,406,"WIFI: -- | DMA: -- | RAM: --",GRAY,&lv_font_montserrat_16);lv_label_set_recolor(_memory_line,true);
    make_label(v,0,429,"L",CYAN,&lv_font_montserrat_16,false);make_label(v,0,449,"R",CYAN,&lv_font_montserrat_16,false);
    _meter_canvas=nullptr;_meter_pixels=static_cast<uint16_t*>(heap_caps_malloc(METER_W*METER_H*sizeof(uint16_t),MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT));
    if(_meter_pixels){
        std::fill_n(_meter_pixels,METER_W*METER_H,rgb565(PANEL));
        _meter_canvas=lv_canvas_create(v);lv_canvas_set_buffer(_meter_canvas,_meter_pixels,METER_W,METER_H,LV_COLOR_FORMAT_RGB565);
        lv_obj_align(_meter_canvas,LV_ALIGN_TOP_LEFT,21,430);lv_obj_clear_flag(_meter_canvas,LV_OBJ_FLAG_CLICKABLE);
        lv_obj_add_event_cb(_meter_canvas,[](lv_event_t *e){free(lv_event_get_user_data(e));},LV_EVENT_DELETE,_meter_pixels);
        const int marks[]={-40,-30,-20,-10,0,10};
        for(int mark:marks){
            char b[16];snprintf(b,sizeof(b),mark==10?"+%d dB":"%d",mark);
            const int x=21+(mark+40)*METER_SEGMENTS*METER_PITCH/50;
            make_label(v,mark==10?x-54:mark==-40?x:x-10,468,b,mark==10?RED:mark==0?GOLD:GRAY,&lv_font_montserrat_16,false);
        }
    }else make_label(v,22,430,"Brak pamieci miernika",RED,&lv_font_montserrat_16);
    auto *volume_title=make_label(v,0,490,"GLOSNOSC SYSTEMOWA",LIME,&lv_font_montserrat_16,false);(void)volume_title;
    _volume_label=make_label(v,0,490,"--%",LIME,&lv_font_montserrat_16,false);lv_obj_align(_volume_label,LV_ALIGN_TOP_RIGHT,0,490);
    _volume_slider=lv_slider_create(v);lv_obj_set_width(_volume_slider,lv_pct(100));lv_obj_set_height(_volume_slider,8);
    lv_obj_align(_volume_slider,LV_ALIGN_TOP_MID,0,521);lv_slider_set_range(_volume_slider,0,100);
    const int volume=std::max(0,std::min(100,board_codec_volume_get()));
    lv_slider_set_value(_volume_slider,volume,LV_ANIM_OFF);setf(_volume_label,"%d%%",volume);
    lv_obj_add_event_cb(_volume_slider,volume_event,LV_EVENT_VALUE_CHANGED,this);
}
void OpenFM::create_diag_view()
{
    auto *v=_diag_view;
    // The full 6-group panel fits the usual 1024x600 viewport; scroll if the system reserves extra space.
    lv_obj_add_flag(v,LV_OBJ_FLAG_SCROLLABLE);lv_obj_set_scroll_dir(v,LV_DIR_VER);lv_obj_set_scrollbar_mode(v,LV_SCROLLBAR_MODE_AUTO);
    make_label(v,0,0,"OpenFM | DIAGNOSTYKA",GREEN,&lv_font_montserrat_24,false);
    _diag_live=make_label(v,0,3,"--",GREEN,&lv_font_montserrat_16,false);lv_obj_align(_diag_live,LV_ALIGN_TOP_RIGHT,0,3);
    _diag_station=make_label(v,0,30,"-",GOLD,&lv_font_montserrat_16);lv_obj_set_width(_diag_station,lv_pct(85));lv_label_set_long_mode(_diag_station,LV_LABEL_LONG_SCROLL_CIRCULAR);
    auto *version=make_label(v,0,30,"V0.9",GRAY,&lv_font_montserrat_16,false);lv_obj_align(version,LV_ALIGN_TOP_RIGHT,0,30);
    int y=51;
#if defined(LV_FONT_MONTSERRAT_14) && LV_FONT_MONTSERRAT_14
    const lv_font_t *body_font=&lv_font_montserrat_14;
    const int body_step=17;
#else
    const lv_font_t *body_font=&lv_font_montserrat_16;
    const int body_step=19;
#endif
    auto heading=[&](const char *t,uint32_t c){make_label(v,0,y,t,c,&lv_font_montserrat_16);y+=19;};
    auto line=[&](int i,const char *t,const lv_font_t *font=nullptr,uint32_t c=GRAY){if(!font)font=body_font;_diag_lines[i]=make_label(v,0,y,t,c,font);lv_label_set_recolor(_diag_lines[i],true);y+=font==&lv_font_montserrat_22?27:body_step;};
    heading("01 | TRANSMISJA HLS / NETWORK",CYAN);
    line(0,"HTTP: -- | TLS: -- | WIFI: --");line(1,"SEG: -- | SIZE: -- | DUR: --");
    line(2,"DL: -- | AVG: -- | MAX: --");line(3,"RX: -- | DL/RT: -- | MB: --");
    heading("02 | BUFOROWANIE I STABILNOSC",CYAN);make_buffer(v,y,_diag_blocks,&_diag_buf);y+=19;
    line(4,"MIN/AVG: -- | PRE: 3 | SEQ: --");line(5,"P: -- | ERR: -- | GAP: -- | REC: -- | DEC: --");
    heading("03 | AUDIO / I2S0 / PCM5102A",RED);
    line(6,"AAC | -- Hz | -- bit | --",&lv_font_montserrat_22,RED);
    line(7,"TS: -- | I2S0: MASTER | Philips");line(8,"DMA: 8 x 256 | TX: --");
    line(9,"BCK: -- | LRCK: --");line(10,"DIN: -- | I2S ERR: --");
    heading("04 | METADANE / ID3",GOLD);
    line(11,"PMT: -- | META PID: -- | ID3: --");line(12,"TAGI: -- | PES: -- | PES ERR: --");line(13,"UTWORY: -- | OD ZMIANY: --");
    heading("05 | PAMIEC / FREERTOS",LIME);
    line(14,"RAM: -- | PSRAM: --");line(15,"DMA: -- | LARGEST: --");line(16,"DMA MIN: -- | RAM MIN: --");line(17,"STACK NET: -- | AUDIO: --");
    heading("06 | CZAS PRACY / SESJA",PINK);
    line(18,"UPTIME: -- | SESJA: --");line(19,"AUDIO: -- | START PCM: --");
    line(20,"ART: -- | T: -- | A: -- | SD: -- | E: --");
    _diag_lines[21]=nullptr;
}
void OpenFM::show_diagnostics()
{
    if(!_diag_view||!_diag_button)return;
    if(!lv_obj_has_flag(_diag_view,LV_OBJ_FLAG_HIDDEN)){ESP_LOGI("OPENFM_UI","[VIEW] playback");show_view(false);return;}
    ESP_LOGI("OPENFM_UI","[VIEW] diagnostics");
    lv_obj_add_flag(_list_view,LV_OBJ_FLAG_HIDDEN);lv_obj_add_flag(_info_view,LV_OBJ_FLAG_HIDDEN);
    lv_obj_clear_flag(_diag_view,LV_OBJ_FLAG_HIDDEN);lv_obj_set_style_bg_color(_diag_button,lv_color_hex(0x087FAF),0);
    set_text(_view_button_label,"LISTA STACJI");
    refresh_diagnostics();
}
void OpenFM::diagnostics_event(lv_event_t *event)
{
    auto *self=static_cast<OpenFM*>(lv_event_get_user_data(event));if(self&&!self->_exit_requested)self->show_diagnostics();
}
void OpenFM::reset_visual_session()
{
    _selection_us=esp_timer_get_time();_track_us=0;_track_count=0;_metadata_version=UINT32_MAX;
    _ram_min=_dma_min=UINT32_MAX;_mem_sample_us=0;_meter_us=0;_log_sample_us=0;
    _rssi_valid=false;_buf_last=-2;
    for(int i=0;i<2;++i){_meter_level[i]=_meter_hold[i]=METER_MIN_DB;_meter_hold_until[i]=0;}
    for(int &n:_meter_prev)n=-1;
    openfm_artwork::stop();poll_artwork();
    if(_art_canvas)lv_obj_add_flag(_art_canvas,LV_OBJ_FLAG_HIDDEN);
    if(_art_icon)lv_obj_clear_flag(_art_icon,LV_OBJ_FLAG_HIDDEN);
}
void OpenFM::poll_artwork()
{
    if(!_art_canvas||!_art_pixels||!_art_icon)return;
    const int r=openfm_artwork::poll(_art_pixels);
    if(r>0){lv_obj_add_flag(_art_icon,LV_OBJ_FLAG_HIDDEN);lv_obj_clear_flag(_art_canvas,LV_OBJ_FLAG_HIDDEN);lv_obj_invalidate(_art_canvas);}
    else if(r<0){lv_obj_add_flag(_art_canvas,LV_OBJ_FLAG_HIDDEN);lv_obj_clear_flag(_art_icon,LV_OBJ_FLAG_HIDDEN);}
}
void OpenFM::meter_timer_cb(lv_timer_t *timer)
{
    auto *self=static_cast<OpenFM*>(lv_timer_get_user_data(timer));if(self&&!self->_exit_requested)self->update_meters();
}
void OpenFM::update_meters()
{
    // Drain peaks even when hidden; RMS is the latest three 50 ms audio windows.
    const auto levels=openfm_engine::take_levels();
    if(!_meter_canvas||!_meter_pixels)return;
    const int64_t now=esp_timer_get_time();
    const float elapsed=_meter_us?std::min(1.0f,(now-_meter_us)/1000000.0f):0.05f;_meter_us=now;
    const bool live=!_paused&&!_pending_channel_id&&openfm_engine::state()==openfm_engine::State::PLAYING;
    int level[2],hold[2];
    for(int c=0;c<2;++c){
        const auto display_db=[](uint32_t p){return p?std::max(METER_MIN_DB,std::min(METER_MAX_DB,20.0f*std::log10(p/32768.0f)+METER_OFFSET_DB)):METER_MIN_DB;};
        const float rms=display_db(live?levels.rms[c]:0);
        const float peak=display_db(live?levels.peak[c]:0);
        if(!live){_meter_level[c]=_meter_hold[c]=METER_MIN_DB;_meter_hold_until[c]=0;}
        else{
            _meter_level[c]=rms;
            if(peak>METER_MIN_DB && peak>=_meter_hold[c]){_meter_hold[c]=peak;_meter_hold_until[c]=now+750000;}
            else if(now>=_meter_hold_until[c])_meter_hold[c]=std::max(_meter_level[c],_meter_hold[c]-24.0f*elapsed);
        }
        level[c]=meter_segments(_meter_level[c]);
        hold[c]=meter_segments(_meter_hold[c])-1;
    }
    if(lv_obj_has_flag(_info_view,LV_OBJ_FLAG_HIDDEN)){for(int &n:_meter_prev)n=-1;return;}
    if(level[0]==_meter_prev[0]&&level[1]==_meter_prev[1]&&hold[0]==_meter_prev[2]&&hold[1]==_meter_prev[3])return;
    _meter_prev[0]=level[0];_meter_prev[1]=level[1];_meter_prev[2]=hold[0];_meter_prev[3]=hold[1];
    std::fill_n(_meter_pixels,METER_W*METER_H,rgb565(PANEL));
    for(int c=0;c<2;++c)for(int j=0;j<METER_SEGMENTS;++j){
        const uint32_t col=j>=level[c]?0x253D52:j<24?0x00DF6D:j<32?GOLD:RED;
        const int x=j*METER_PITCH,y=c*20;
        for(int yy=y;yy<y+15;++yy)for(int xx=x;xx<x+10;++xx)_meter_pixels[yy*METER_W+xx]=rgb565(col);
        if(j==hold[c])for(int yy=y;yy<y+15;++yy)_meter_pixels[yy*METER_W+x+8]=0xffff;
    }
    lv_obj_invalidate(_meter_canvas);
}
void OpenFM::refresh_diagnostics()
{
    if(!_status_label)return;
    const int64_t now=esp_timer_get_time();
    const bool valid=openfm::station(_station_index).fixed_id!=0;
    const bool current=valid&&!_pending_channel_id;
    const auto state=openfm_engine::state();
    const auto info=current?openfm_engine::audio_info():openfm_engine::AudioInfo{};
    const auto d=current?openfm_engine::diagnostics():openfm_engine::Diagnostics{};
    const auto m=current?OpenFmMetadata::diagnostic_snapshot():OpenFmMetadata::DiagnosticInfo{};
    const bool live=current&&!_paused&&state==openfm_engine::State::PLAYING&&d.first_pcm_us;
    const char *status=status_name(state,_paused,_pending_channel_id!=0,valid);
    if(strcmp(status,"LIVE")==0&&!d.first_pcm_us)status="BUFFER";
    if(strcmp(lv_label_get_text(_live_label),status)!=0){set_text(_live_label,status);lv_obj_set_style_text_color(_live_label,lv_color_hex(status_color(status)),0);}
    if(strcmp(lv_label_get_text(_diag_live),status)!=0){set_text(_diag_live,status);lv_obj_set_style_text_color(_diag_live,lv_color_hex(status_color(status)),0);}
    if(!_mem_sample_us||now-_mem_sample_us>=2000000){
        _mem_sample_us=now;
        const uint32_t ram=MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT,dma=MALLOC_CAP_INTERNAL|MALLOC_CAP_DMA;
        _ram=heap_caps_get_free_size(ram);_dma=heap_caps_get_free_size(dma);_largest_dma=heap_caps_get_largest_free_block(dma);_psram=heap_caps_get_free_size(MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);
        _ram_min=std::min(_ram_min,_ram);_dma_min=std::min(_dma_min,_dma);
    }
    const bool playing=live||(_paused&&d.first_pcm_us);
    _rssi=d.rssi;_rssi_valid=current&&d.rssi_valid&&d.rssi_sample_us>0&&now-d.rssi_sample_us<15000000LL;
    char wifi[24],http[12],rate[16],bits[12],ts[12],session[24],uptime[24],audio[24],track[24],start[24];
    if(_rssi_valid)snprintf(wifi,sizeof(wifi),"%d dBm",_rssi);else strcpy(wifi,"--");
    fmt_optional(http,sizeof(http),d.http_status,d.http_status>0);
    fmt_optional(rate,sizeof(rate),info.sample_rate,playing&&info.sample_rate);
    fmt_optional(bits,sizeof(bits),info.bits_per_sample,playing&&info.bits_per_sample);
    fmt_optional(ts,sizeof(ts),info.ts_kbps,playing&&info.ts_kbps);
    clock_string(session,_selection_us&&now>=_selection_us?(now-_selection_us)/1000000ULL:0);
    clock_string(uptime,now/1000000ULL);clock_string(audio,d.audio_us/1000000ULL);
    if(_track_us&&now>=_track_us)short_time(track,(now-_track_us)/1000000ULL);else strcpy(track,"--");
    if(d.first_pcm_us>=_selection_us&&d.first_pcm_us&&_selection_us)snprintf(start,sizeof(start),"%.2f s",(d.first_pcm_us-_selection_us)/1000000.0);else strcpy(start,"--");
    const char *id3=_track_us?"OK":"--";
    const char *channels=d.channels==2?"Stereo":d.channels==1?"Mono":"--";
    setf(_track_time,"UTWOR: %s | #%s ID3: %s#",track,_track_us?"00FF7B":"A0B4C5",id3);
    setf(_audio_info_label,"AAC | TS: %s kb/s | %s Hz | %s bit",ts,rate,bits);
    if(_paused)set_text(_status_label,"Pauza - wznowienie transmisji na zywo");
    else if(!valid)set_text(_status_label,"Ta stacja nie ma potwierdzonego ID OpenFM.");
    else if(_pending_channel_id)set_text(_status_label,"Przelaczanie stacji / oczekiwanie...");
    else if(live)setf(_status_label,"Odtwarzanie HLS/AAC | %s | #%s HTTP: %s#",channels,d.http_status==200||d.http_status==206?"00FF7B":d.http_status?"FF5050":"A0B4C5",http);
    else if(state==openfm_engine::State::PLAYING&&!d.first_pcm_us)set_text(_status_label,"Buforowanie / start PCM...");
    else set_text(_status_label,openfm_engine::state_text());
    const unsigned buf=current&&!_paused&&openfm_engine::is_running()?std::min(4U,openfm_engine::buffered_segments()):0;
    const unsigned reb=current?openfm_engine::rebuffer_count():0;
    const uint32_t buf_col[]={RED,ORANGE,GOLD,LIME,GREEN};
    const char *buf_hex[]={"FF5050","FFA600","FFD700","9CFF29","00FF7B"};
    const bool buf_known=current&&!_paused&&openfm_engine::is_running();
    char reserve[24];if(buf_known&&!d.queue_unknown&&d.queue_count==buf)snprintf(reserve,sizeof(reserve),"%.1f s",d.queue_ms/1000.0);else strcpy(reserve,"--");
    const int buf_state=buf_known?(int)buf:-1;
    if(_buf_last!=buf_state){
        _buf_last=buf_state;
        for(int j=0;j<4;++j){const uint32_t color=buf_known&&(unsigned)j<buf?buf_col[buf]:0x253D52;
            lv_obj_set_style_bg_color(_main_blocks[j],lv_color_hex(color),0);lv_obj_set_style_bg_color(_diag_blocks[j],lv_color_hex(color),0);}
    }
    if(buf_known){setf(_main_buf,"#%s %u/4# | #FF69B4 RES: %s# | #%s P:%u#",buf_hex[buf],buf,reserve,errors_color(reb),reb);setf(_diag_buf,"#%s %u/4# | #FF69B4 RES: %s#",buf_hex[buf],buf,reserve);}
    else{set_text(_main_buf,"--/4 | RES: -- | P: --");set_text(_diag_buf,"--/4 | RES: --");}
    char dl[16],avg[16],maxdl[16],rx[16],size[16],count[16],seq[24],dur[24],ratio[16];
    fmt_optional(dl,sizeof(dl),d.download_ms,d.downloaded);fmt_optional(avg,sizeof(avg),d.downloaded?d.download_sum_ms/d.downloaded:0,d.downloaded);
    fmt_optional(maxdl,sizeof(maxdl),d.max_ms,d.downloaded);fmt_optional(rx,sizeof(rx),d.rx_kbps,d.rx_kbps);
    fmt_optional(size,sizeof(size),d.last_bytes,d.downloaded);fmt_optional(count,sizeof(count),d.downloaded,d.downloaded);
    if(d.downloaded)snprintf(seq,sizeof(seq),"%lld",(long long)d.last_sequence);else strcpy(seq,"--");
    if(d.duration_ms)snprintf(dur,sizeof(dur),"%.1f s",d.duration_ms/1000.0);else strcpy(dur,"--");
    const double rt=d.duration_ms?100.0*d.download_ms/d.duration_ms:0;
    if(d.duration_ms&&d.downloaded)snprintf(ratio,sizeof(ratio),"%.1f%%",rt);else strcpy(ratio,"--");
    setf(_segment_info_label,"SEG: %s | %s B | SEQ: %s",count,size,seq);
    setf(_download_line,"#00FFFF DL: %s ms# | #9CFF29 AVG: %s ms# | #FF69B4 RX: %s kb/s#",dl,avg,rx);
    setf(_session_line,"SESJA: %s | #%s ERR:%u# | #%s GAP:%u# | #%s REC:%u#",session,errors_color(d.errors),(unsigned)d.errors,errors_color(d.gaps),(unsigned)d.gaps,errors_color(d.recoveries),(unsigned)d.recoveries);
    const char *ramcolor=resource_color(_ram,96*1024,64*1024,48*1024),*dmacolor=resource_color(_dma,64*1024,32*1024,20*1024),*largestcolor=resource_color(_largest_dma,32*1024,16*1024,8*1024);
    const char *wcolor=_rssi_valid?rssi_color(_rssi):"A0B4C5";
    setf(_memory_line,"#%s WIFI: %s# | #%s DMA: %uK#/#%s %uK# | #%s RAM: %uK#",wcolor,wifi,dmacolor,_dma/1024,largestcolor,_largest_dma/1024,ramcolor,_ram/1024);
    if(!_log_sample_us||now-_log_sample_us>=5000000){
        _log_sample_us=now;
        ESP_LOGI("OPENFM_DIAG","[DIAG] OFM%u status=%s HTTP=%u SEG=%u DL=%u ms AVG=%u ms MAX=%u ms RX=%u kb/s DUR=%u ms BUF=%u/4 RES=%s P=%u ERR=%u GAP=%u REC=%u DEC=%u I2S_ERR=%u RAM=%u DMA=%u DMA_LARGEST=%u PSRAM=%u RSSI=%s",
            (unsigned)openfm::station(_station_index).fixed_id,status,(unsigned)d.http_status,(unsigned)d.downloaded,(unsigned)d.download_ms,(unsigned)(d.downloaded?d.download_sum_ms/d.downloaded:0),(unsigned)d.max_ms,(unsigned)d.rx_kbps,(unsigned)d.duration_ms,buf,reserve,reb,(unsigned)d.errors,(unsigned)d.gaps,(unsigned)d.recoveries,(unsigned)d.decoder_errors,(unsigned)d.i2s_errors,(unsigned)_ram,(unsigned)_dma,(unsigned)_largest_dma,(unsigned)_psram,wifi);
    }
    if(lv_obj_has_flag(_diag_view,LV_OBJ_FLAG_HIDDEN))return;
    const char *httpcolor=d.http_status==200||d.http_status==206?"00FF7B":d.http_status?"FF5050":"A0B4C5";
    setf(_diag_lines[0],"#%s HTTP: %s# | #%s TLS: %s# | #%s WIFI: %s#",httpcolor,http,d.tls_known?"00FF7B":"A0B4C5",d.tls_known&&d.tls_ok?"OK":"--",wcolor,wifi);
    setf(_diag_lines[1],"SEG: %s | SIZE: %s B | DUR: %s",count,size,dur);
    setf(_diag_lines[2],"#00FFFF DL: %s ms# | #9CFF29 AVG: %s ms# | #FFD700 MAX: %s ms#",dl,avg,maxdl);
    setf(_diag_lines[3],"#FF69B4 RX: %s kb/s# | #%s DL/RT: %s# | MB: %.1f",rx,d.duration_ms?ratio_color((uint32_t)rt):"A0B4C5",ratio,d.total_bytes/1000000.0);
    if(d.queue_samples)setf(_diag_lines[4],"MIN/AVG: %u/%.1f | PRE: 3 | SEQ: %s",(unsigned)d.queue_min,(double)d.queue_sum/d.queue_samples,seq);else setf(_diag_lines[4],"MIN/AVG: -- | PRE: 3 | SEQ: %s",seq);
    setf(_diag_lines[5],"#%s P:%u# | #%s ERR:%u# | #%s GAP:%u# | #%s REC:%u# | #%s DEC:%u#",errors_color(reb),reb,errors_color(d.errors),(unsigned)d.errors,errors_color(d.gaps),(unsigned)d.gaps,errors_color(d.recoveries),(unsigned)d.recoveries,errors_color(d.decoder_errors),(unsigned)d.decoder_errors);
    setf(_diag_lines[6],"AAC | %s Hz | %s bit | %s",rate,bits,channels);
    setf(_diag_lines[7],"TS: %s kb/s | I2S0: MASTER | Philips",ts);
    char tx[16],bck[16],lrck[16],din[16];fmt_optional(tx,sizeof(tx),d.tx_bps,d.tx_bps);fmt_optional(bck,sizeof(bck),d.bck_hz,d.bck_valid);fmt_optional(lrck,sizeof(lrck),d.lrck_hz,d.lrck_valid);fmt_optional(din,sizeof(din),d.din_edges,d.din_valid);
    setf(_diag_lines[8],"DMA: 8 x 256 | TX: %s B/s",tx);
    setf(_diag_lines[9],"#00FFFF BCK: %s Hz | LRCK: %s Hz#",bck,lrck);
    setf(_diag_lines[10],"DIN: %s edges/s | #%s I2S ERR: %u#",din,errors_color(d.i2s_errors),(unsigned)d.i2s_errors);
    char pmt[12],pid[12];if(m.pmt!=0x1fff)snprintf(pmt,sizeof(pmt),"0x%X",(unsigned)m.pmt);else strcpy(pmt,"--");if(m.pid!=0x1fff)snprintf(pid,sizeof(pid),"0x%X",(unsigned)m.pid);else strcpy(pid,"--");
    setf(_diag_lines[11],"PMT: %s | META PID: %s | #%s ID3: %s#",pmt,pid,_track_us?"00FF7B":"A0B4C5",id3);
    setf(_diag_lines[12],"TAGI: %u | PES: %u | #%s PES ERR: %u#",(unsigned)m.tags,(unsigned)m.pes,errors_color(m.pes_bad),(unsigned)m.pes_bad);
    setf(_diag_lines[13],"UTWORY: %u | OD ZMIANY: %s",(unsigned)_track_count,track);
    setf(_diag_lines[14],"#%s RAM: %u KiB# | #9CFF29 PSRAM: %.1f MiB#",ramcolor,_ram/1024,_psram/1048576.0);
    setf(_diag_lines[15],"#%s DMA: %u KiB# | #%s LARGEST: %u KiB#",dmacolor,_dma/1024,largestcolor,_largest_dma/1024);
    setf(_diag_lines[16],"#%s DMA MIN: %u KiB# | #%s RAM MIN: %u KiB#",resource_color(_dma_min,64*1024,32*1024,20*1024),_dma_min/1024,resource_color(_ram_min,96*1024,64*1024,48*1024),_ram_min/1024);
    char stacknet[16],stackaud[16];fmt_optional(stacknet,sizeof(stacknet),d.net_stack,d.net_stack);fmt_optional(stackaud,sizeof(stackaud),d.audio_stack,d.audio_stack);
    setf(_diag_lines[17],"STACK NET: %s B | AUDIO: %s B",stacknet,stackaud);
    setf(_diag_lines[18],"UPTIME: %s | SESJA: %s",uptime,session);
    setf(_diag_lines[19],"AUDIO: %s | START PCM: %s",audio,start);
    const auto art=openfm_artwork::diagnostics();
    setf(_diag_lines[20],"ART: %u/%u | T:%u A:%u SD:%u E:%u",(unsigned)(art.tracks+art.artists+art.sd),(unsigned)art.total,(unsigned)art.tracks,(unsigned)art.artists,(unsigned)art.sd,(unsigned)art.errors);
}

void OpenFM::show_view(bool list)
{
    if (!_list_view || !_info_view || !_view_button_label) return;
    if(_diag_view)lv_obj_add_flag(_diag_view,LV_OBJ_FLAG_HIDDEN);
    if(_diag_button)lv_obj_set_style_bg_color(_diag_button,lv_color_hex(0x183A58),0);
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
    setf(_station_pos,"%u",static_cast<unsigned>(_station_index+1));
    if(s.fixed_id)setf(_id_label,"OFM%u",(unsigned)s.fixed_id);else set_text(_id_label,"BRAK ID");
    if(s.fixed_id)setf(_diag_station,"%s | OFM%u",s.name,(unsigned)s.fixed_id);else setf(_diag_station,"%s | BRAK ID",s.name);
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
    reset_visual_session();
    if (_play_label) lv_label_set_text(_play_label, LV_SYMBOL_PAUSE);
    const auto &station = openfm::station(_station_index);
    ESP_LOGI("OPENFM_UI","[SELECT] station=%u id=OFM%u name=%s",(unsigned)(_station_index+1),(unsigned)station.fixed_id,station.name);
    if (_artist_label) lv_label_set_text(_artist_label, "-");
    if (_track_label) lv_label_set_text(_track_label, "-");
    if (_audio_info_label) lv_label_set_text(_audio_info_label, "AAC | TS: -- | -- Hz | -- bit");
    if (_segment_info_label) lv_label_set_text(_segment_info_label, "SEG: -- | -- B | SEQ: --");
    _metadata_version = UINT32_MAX;
    if (!station.fixed_id) {
        _pending_channel_id = 0;
        openfm_engine::stop();
        lv_label_set_text(_status_label, "Ta stacja nie ma potwierdzonego ID OpenFM.");
        refresh_diagnostics();
        return;
    }

    _pending_channel_id = station.fixed_id;
    if (openfm_engine::is_running()) {
        openfm_engine::stop();
        lv_label_set_text(_status_label, "Przelaczanie stacji...");
    } else if (!openfm_artwork::busy() && openfm_engine::start(_pending_channel_id)) {
        _pending_channel_id = 0;
        lv_label_set_text(_status_label, "Laczenie z OpenFM...");
    } else {
        lv_label_set_text(_status_label, "Oczekiwanie na zasoby / start...");
    }
    refresh_diagnostics();
}

void OpenFM::status_timer_cb(lv_timer_t *timer)
{
    auto *self = static_cast<OpenFM *>(lv_timer_get_user_data(timer));
    if (!self || !self->_status_label) return;
    self->update_clock();
    if (self->_exit_requested) {
        if (!openfm_engine::is_running() && !openfm_artwork::busy()) {
            if (!self->notifyCoreClosed()) self->_exit_requested = false;
        }
        return;
    }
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

    if(self->_paused){self->refresh_diagnostics();return;}
    if (self->_pending_channel_id && !openfm_engine::is_running() && !openfm_artwork::busy() &&
        (openfm_engine::state() == openfm_engine::State::STOPPED ||
         openfm_engine::state() == openfm_engine::State::ERROR)) {
        if (openfm_engine::start(self->_pending_channel_id)) {
            self->_pending_channel_id = 0;
        }
    }
    if (!self->_pending_channel_id && openfm::station(self->_station_index).fixed_id && openfm_engine::state()==openfm_engine::State::PLAYING) {
        std::string artist,title;uint32_t version=0;
        const bool present=OpenFmMetadata::snapshot(artist,title,version);
        if(version!=self->_metadata_version){
            self->_metadata_version=version;
            const char *a=artist.empty()?"-":artist.c_str(), *t=title.empty()?"-":title.c_str();
            const bool changed=strcmp(lv_label_get_text(self->_artist_label),a)||strcmp(lv_label_get_text(self->_track_label),t);
            set_text(self->_artist_label,a);set_text(self->_track_label,t);
            if(changed && present){++self->_track_count;self->_track_us=esp_timer_get_time();}
            if(!present)self->_track_us=0;
        }
        if(self->_art_canvas)openfm_artwork::request(artist,title);
    }else if(!self->_pending_channel_id && openfm_engine::state()==openfm_engine::State::ERROR){openfm_artwork::stop();}
    self->poll_artwork();
    self->refresh_diagnostics();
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
        openfm_artwork::stop();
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
    openfm_artwork::stop();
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
    openfm_artwork::stop();
    if(_meter_timer){lv_timer_delete(_meter_timer);_meter_timer=nullptr;}
    _art_canvas=nullptr;_art_icon=nullptr;_art_pixels=nullptr;_meter_canvas=nullptr;_meter_pixels=nullptr;
    _diag_view=nullptr;_diag_button=nullptr;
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
