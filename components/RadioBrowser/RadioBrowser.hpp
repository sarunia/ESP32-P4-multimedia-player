#pragma once
#include "systems/phone/esp_brookesia_phone_app.hpp"
#include "lvgl.h"
#include "RadioServices.hpp"
#include "BrowserApi.hpp"
#include "BrowserPageCache.hpp"
#include "BrowserPageHistory.hpp"
#include "RadioEngine.hpp"
#include <cstdint>
namespace esp_brookesia::apps {
class RadioBrowser final:public systems::phone::App {
public: static RadioBrowser *requestInstance(bool use_status_bar=false,bool use_navigation_bar=false); ~RadioBrowser() override=default;
protected: RadioBrowser(bool,bool);bool run() override;bool back() override;bool close() override;bool init() override;bool deinit() override;bool pause() override;bool resume() override;
private:
 enum class View{Info,Stations,Favorites,Search,Diagnostics}; static RadioBrowser *_instance; View _view=View::Info;
 std::vector<browser_api::Station> _stations; size_t _station=0,_highlight=0;
 std::vector<browser_api::Station> _favorites;
 browser_api::Station _playing;
 bool _owns_radio=false,_suspended=false,_search_pending=false,_has_next=false;
 browser_api::Query _last_query,_queued_query,_saved_filter;
 std::vector<unsigned> _page_offsets;
 browser_api::PageCache _page_backup;
 browser_api::PageHistory _page_history;
 bool _new_query=false;
 bool _recovery_attempted=false,_recovery_resume=false;
 uint32_t _recovery_resume_at=0;
 bool recover_search(const char* reason);
 void resume_recovered_audio();
 uint32_t _quiet_since=0;
 size_t _quiet_ram=0,_quiet_dma=0,_quiet_largest=0;
 void install_page(browser_api::Result& r,bool cached);
 bool _search_launch_pending=false,_search_cancelled=false,_search_prepared=false;
 bool _mem_check_pending=false;
 uint32_t _search_started=0,_mem_check_started=0;
 void restore_page();void release_page_rows();
 std::string _click_uuid;uint32_t _click_started=0;
 lv_obj_t *_player_root=nullptr,*_search_view=nullptr,*_search_name=nullptr,*_search_tag=nullptr,*_search_country=nullptr,*_search_language=nullptr,*_search_codec=nullptr,*_search_min=nullptr,*_search_max=nullptr,*_search_sort=nullptr,*_search_hide=nullptr,*_search_keyboard=nullptr,*_search_status=nullptr,*_search_country_choice=nullptr,*_search_tag_choice=nullptr,*_page_controls=nullptr;
 std::string _filter_text[4];
 uint16_t _filter_selected[6]{};
 bool _filter_checked=true;
 void release_search_form();void create_keyboard();
 void create_search_view();void open_search();void hide_keyboard();void submit_search(unsigned page,bool new_query);bool read_filter(browser_api::Query& q);void confirm_search();void receive_search();void cancel_search();void reset_filters();void apply_preset(unsigned);void refresh_filter_info();static void filter_changed_event(lv_event_t*);static void genre_quick_event(lv_event_t*);size_t result_index()const;
 static void search_event(lv_event_t*);static void reset_event(lv_event_t*);static void search_back_event(lv_event_t*);static void text_input_event(lv_event_t*);static void keyboard_done_event(lv_event_t*);static void previous_page_event(lv_event_t*);static void next_page_event(lv_event_t*);static void preset_event(lv_event_t*);static void country_preset_event(lv_event_t*);static void tag_preset_event(lv_event_t*);
 bool _active_favorite=false,_favorites_loaded=false;
 lv_obj_t *_favorite_controls=nullptr,*_favorite_notice=nullptr,*_favorite_view_label=nullptr,*_favorite_add_label=nullptr;
 size_t list_count() const;
 const browser_api::Station* active_station() const;
 size_t favorite_index() const;
 void load_favorites();bool save_favorites(const std::vector<browser_api::Station>&);
 void add_favorite();void edit_favorite(int);void start_favorite(size_t);void start_selected(const browser_api::Station&);
 static constexpr uint32_t UI_TIMEOUT_MS=15000U;
 uint32_t _favorite_notice_started=0;
 bool _favorite_notice_active=false;
 void favorite_notice(const std::string&,const char* category="FAVORITES");
 void update_ui_timeouts(uint32_t now);
 static void favorite_add_event(lv_event_t*);static void favorite_view_event(lv_event_t*);
 static void favorite_delete_event(lv_event_t*);static void favorite_up_event(lv_event_t*);static void favorite_down_event(lv_event_t*);static void favorite_play_event(lv_event_t*);static void favorite_back_event(lv_event_t*);
 bool _paused=false,_muted=false,_exit_requested=false,_pending=false;
 bool _fallback_attempted=false,_had_pcm=false;
 char _number[5]{};uint8_t _number_len=0;alignas(4) uint16_t _clock_pixels[180*36]{};char _clock_last[9]{};
 alignas(4) uint16_t _weather_pixels[48*48]{};std::string _weather_icon_last;
 lv_obj_t *_info_view=nullptr,*_list_view=nullptr,*_list_title=nullptr,*_station_list=nullptr,*_caption=nullptr,*_station_pos_label=nullptr,*_station_total_label=nullptr,*_bank_pos_label=nullptr,*_bank_total_label=nullptr,*_artist=nullptr,*_track=nullptr,*_station_label=nullptr,*_weather=nullptr,*_weather2=nullptr,*_weather_canvas=nullptr,*_calendar_view=nullptr,*_date=nullptr,*_calendar=nullptr,*_audio_info=nullptr,*_status_label=nullptr,*_volume_label=nullptr,*_volume_slider=nullptr,*_input_label=nullptr,*_view_button_label=nullptr,*_clock_canvas=nullptr,*_mute_label=nullptr,*_play_label=nullptr,*_bank_plus_label=nullptr;
 static constexpr size_t STATION_ROW_POOL=15;
 lv_obj_t *_station_extent=nullptr;
 lv_obj_t *_station_rows[STATION_ROW_POOL]{};
 size_t _station_first_row=0;
 bool _station_rows_updating=false;
 void update_station_rows(bool force=false);
 static void station_scroll_event(lv_event_t*);
 lv_obj_t *_diag_view=nullptr,*_diag_button=nullptr,*_diag_station=nullptr,*_diag_state=nullptr,*_diag_audio=nullptr,*_diag_pcm=nullptr,*_diag_api=nullptr,*_diag_api_result=nullptr,*_diag_ram=nullptr,*_diag_dma=nullptr,*_diag_min=nullptr,*_diag_uptime=nullptr,*_diag_meta=nullptr,*_diag_levels=nullptr,*_diag_api_note=nullptr,*_diag_stack=nullptr,*_diag_start=nullptr;
 lv_obj_t *_meter_canvas=nullptr;uint16_t* _meter_pixels=nullptr;lv_timer_t *_meter_timer=nullptr;
 float _meter_hold[2]{-40,-40};int64_t _meter_until[2]{},_meter_at=0,_meter_log_at=0;int _meter_prev[4]{-1,-1,-1,-1};
 uint32_t _ram_min=UINT32_MAX,_dma_min=UINT32_MAX,_largest_min=UINT32_MAX,_diag_sample=0,_diag_open=0;
 unsigned _api_ok=0,_api_fail=0,_api_raw=0,_api_skipped=0,_api_ms=0,_api_stack=0;std::string _api_note;
 uint32_t _play_started=0,_first_pcm_ms=0;
 bool _art_was_busy=false,_art_cleanup_pending=false;uint32_t _art_cleanup_at=0;
 bool _stop_mem_pending=false;uint32_t _meter_rate=0;
 void stop_engine_logged();void create_diagnostics();void release_diagnostics();void clear_diagnostic_handles();void ensure_meter_canvas();void release_meter_canvas();
 void create_meter();void update_meter();void refresh_diagnostics(const radio_engine::Info&);void reset_meter();
 static void meter_timer_cb(lv_timer_t*);static void diagnostics_event(lv_event_t*);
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
 size_t count()const;void refresh_caption();void refresh_indicators();void show_view(View);void render_rows();void highlight(size_t);void start_station(size_t);void next(int);void commit();void append_digit(char);void request_exit();void update_clock();
 static void bank_plus_event(lv_event_t*);static void view_event(lv_event_t*);static void station_row_event(lv_event_t*);static void keypad_event(lv_event_t*);static void volume_event(lv_event_t*);static void mute_event(lv_event_t*);static void playback_event(lv_event_t*);static void exit_event(lv_event_t*);static void status_timer_cb(lv_timer_t*);
};
}
