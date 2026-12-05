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
