#pragma once
#include "systems/phone/esp_brookesia_phone_app.hpp"
#include "lvgl.h"
#include "RadioServices.hpp"
#include <cstdint>
namespace esp_brookesia::apps {
class InternetRadio final:public systems::phone::App {
public: static InternetRadio *requestInstance(bool use_status_bar=false,bool use_navigation_bar=false); ~InternetRadio() override=default;
protected: InternetRadio(bool,bool);bool run() override;bool back() override;bool close() override;bool init() override;bool deinit() override;bool pause() override;bool resume() override;
private:
 enum class View{Info,Stations,Favorites}; static InternetRadio *_instance; View _view=View::Info;
 std::vector<radio_services::Station> _stations; int _bank=1; int _bank_choice=0; unsigned _bank_generation=0; size_t _station=0,_highlight=0;
 std::vector<radio_services::Station> _favorites;
 radio_services::Station _favorite_station;
 bool _active_favorite=false,_favorites_loaded=false;
 lv_obj_t *_favorite_controls=nullptr,*_favorite_notice=nullptr,*_favorite_view_label=nullptr,*_favorite_add_label=nullptr;
 size_t list_count() const;
 const radio_services::Station* active_station() const;
 size_t favorite_index() const;
 void load_favorites();bool save_favorites(const std::vector<radio_services::Station>&);
 void add_favorite();void edit_favorite(int);void start_favorite(size_t);void start_selected(const radio_services::Station&);
 static constexpr uint32_t UI_TIMEOUT_MS=15000U;
 uint32_t _favorite_notice_started=0,_bank_choice_started=0;
 bool _favorite_notice_active=false;
 void favorite_notice(const std::string&);
 void update_ui_timeouts(uint32_t now);
 static void favorite_add_event(lv_event_t*);static void favorite_view_event(lv_event_t*);
 static void favorite_delete_event(lv_event_t*);static void favorite_up_event(lv_event_t*);static void favorite_down_event(lv_event_t*);static void favorite_play_event(lv_event_t*);static void favorite_back_event(lv_event_t*);
 bool _paused=false,_muted=false,_exit_requested=false,_pending=false;
 char _number[5]{};uint8_t _number_len=0;alignas(4) uint16_t _clock_pixels[180*36]{};char _clock_last[9]{};
 alignas(4) uint16_t _weather_pixels[48*48]{};std::string _weather_icon_last;
 lv_obj_t *_info_view=nullptr,*_list_view=nullptr,*_list_title=nullptr,*_station_list=nullptr,*_caption=nullptr,*_station_pos_label=nullptr,*_station_total_label=nullptr,*_bank_pos_label=nullptr,*_bank_total_label=nullptr,*_artist=nullptr,*_track=nullptr,*_station_label=nullptr,*_weather=nullptr,*_weather2=nullptr,*_weather_canvas=nullptr,*_calendar_view=nullptr,*_date=nullptr,*_calendar=nullptr,*_audio_info=nullptr,*_status_label=nullptr,*_volume_label=nullptr,*_volume_slider=nullptr,*_input_label=nullptr,*_view_button_label=nullptr,*_clock_canvas=nullptr,*_mute_label=nullptr,*_play_label=nullptr,*_bank_plus_label=nullptr,*_bank_minus_label=nullptr;
 static constexpr size_t STATION_ROW_POOL=15;
 lv_obj_t *_station_extent=nullptr;
 lv_obj_t *_station_rows[STATION_ROW_POOL]{};
 size_t _station_first_row=0;
 bool _station_rows_updating=false;
 void update_station_rows(bool force=false);
 static void station_scroll_event(lv_event_t*);
 lv_obj_t *_diag_url=nullptr,*_diag_buffer=nullptr,*_diag_errors=nullptr,*_diag_session=nullptr,*_diag_times=nullptr;
 lv_obj_t *_url_view=nullptr;
 uint32_t _url_started=0;
 int32_t _url_distance=0;
 bool _url_visible=false,_url_end_hold=false;
 void set_diag_url(const std::string&);
 void update_diag_url(uint32_t);
 lv_timer_t *_status_timer=nullptr,*_calendar_timer=nullptr;
 std::vector<std::string> _calendar_pages;
 size_t _calendar_index=0;
 uint32_t _calendar_started=0;
 int32_t _calendar_distance=0;
 bool _calendar_active=false,_calendar_visible=false,_calendar_end_hold=false;
 void update_calendar_pages(const radio_services::Data &);
 void begin_calendar_page(uint32_t);
 static void calendar_timer_cb(lv_timer_t *);
 size_t count()const;void refresh_caption();void refresh_indicators();void show_view(View);void render_rows();void highlight(size_t);void start_station(size_t);void load_bank(int);void choose_bank(int);void show_bank_choice(int);void next(int);void commit();void append_digit(char);void request_exit();void update_clock();
 static void bank_plus_event(lv_event_t*);static void bank_minus_event(lv_event_t*);static void view_event(lv_event_t*);static void station_row_event(lv_event_t*);static void keypad_event(lv_event_t*);static void volume_event(lv_event_t*);static void mute_event(lv_event_t*);static void playback_event(lv_event_t*);static void exit_event(lv_event_t*);static void status_timer_cb(lv_timer_t*);
};
}
