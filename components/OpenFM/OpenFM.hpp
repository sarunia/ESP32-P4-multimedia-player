#pragma once
#include "systems/phone/esp_brookesia_phone_app.hpp"
#include "lvgl.h"
#include <stdint.h>

namespace esp_brookesia::apps {
class OpenFM final : public systems::phone::App {
public:
    static OpenFM *requestInstance(bool use_status_bar = false, bool use_navigation_bar = false);
    ~OpenFM() override = default;
protected:
    OpenFM(bool use_status_bar, bool use_navigation_bar);
    bool run() override;
    bool back() override;
    bool close() override;
    bool init() override;
    bool deinit() override;
    bool pause() override;
    bool resume() override;
private:
    static OpenFM *_instance;
    static void mute_event(lv_event_t *event);
    static void playback_event(lv_event_t *event);
    static void exit_event(lv_event_t *event);
    void request_exit();
    void update_clock();
    bool _paused = false;
    bool _muted = false;
    bool _exit_requested = false;
    lv_obj_t *_mute_label = nullptr;
    lv_obj_t *_play_label = nullptr;
    lv_obj_t *_clock_canvas = nullptr;
    alignas(4) uint16_t _clock_pixels[180 * 36]{};
    char _clock_last[9]{};
    static void view_event(lv_event_t *event);
    static void diagnostics_event(lv_event_t *event);
    static void meter_timer_cb(lv_timer_t *timer);
    void create_info_view();
    void create_diag_view();
    void refresh_diagnostics();
    void reset_visual_session();
    void poll_artwork();
    void show_diagnostics();
    void update_meters();
    lv_obj_t *make_label(lv_obj_t *parent,int x,int y,const char *text,uint32_t color,const lv_font_t *font,bool wide=true);
    lv_obj_t *make_buffer(lv_obj_t *parent,int y,lv_obj_t **blocks,lv_obj_t **value);
    lv_obj_t *_diag_view=nullptr,*_diag_button=nullptr,*_station_pos=nullptr,*_live_label=nullptr;
    lv_obj_t *_track_time=nullptr,*_main_buf=nullptr,*_diag_buf=nullptr,*_download_line=nullptr,*_session_line=nullptr,*_memory_line=nullptr;
    lv_obj_t *_main_blocks[4]{}, *_diag_blocks[4]{};
    lv_obj_t *_diag_station=nullptr,*_diag_live=nullptr,*_diag_lines[22]{};
    lv_obj_t *_art_canvas=nullptr,*_art_icon=nullptr,*_meter_canvas=nullptr;
    uint16_t *_art_pixels=nullptr,*_meter_pixels=nullptr;
    lv_timer_t *_meter_timer=nullptr;
    int64_t _selection_us=0,_track_us=0,_mem_sample_us=0,_meter_us=0,_log_sample_us=0;
    uint32_t _track_count=0,_ram=0,_dma=0,_largest_dma=0,_psram=0,_ram_min=UINT32_MAX,_dma_min=UINT32_MAX;
    int _rssi=0,_buf_last=-2;
    bool _rssi_valid=false;
    float _meter_level[2]{-40,-40},_meter_hold[2]{-40,-40};
    int64_t _meter_hold_until[2]{};
    int _meter_prev[4]{-1,-1,-1,-1};
    static void keypad_event(lv_event_t *event);
    static void station_row_event(lv_event_t *event);
    static void volume_event(lv_event_t *event);
    static void status_timer_cb(lv_timer_t *timer);
    void select_station(size_t index);
    void refresh_station();
    void show_view(bool list);
    void highlight_station(size_t index);
    void append_digit(char digit);
    void commit_number();
    void start_selected_station();
    lv_obj_t *_station_label = nullptr;
    lv_obj_t *_id_label = nullptr;
    lv_obj_t *_status_label = nullptr;
    lv_obj_t *_artist_label = nullptr;
    lv_obj_t *_track_label = nullptr;
    lv_obj_t *_audio_info_label = nullptr;
    lv_obj_t *_segment_info_label = nullptr;
    uint32_t _metadata_version = UINT32_MAX;
    size_t _highlight_index = 0;
    lv_obj_t *_station_list = nullptr;
    lv_obj_t *_list_view = nullptr;
    lv_obj_t *_info_view = nullptr;
    lv_obj_t *_view_button_label = nullptr;
    lv_obj_t *_input_label = nullptr;
    lv_obj_t *_volume_label = nullptr;
    lv_obj_t *_volume_slider = nullptr;
    lv_timer_t *_status_timer = nullptr;
    uint16_t _pending_channel_id = 0;
    size_t _station_index = 0;
    char _number[5] = {};
    uint8_t _number_len = 0;
};
}
