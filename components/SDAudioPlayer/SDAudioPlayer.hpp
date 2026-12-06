#pragma once
#include "systems/phone/esp_brookesia_phone_app.hpp"
#include "lvgl.h"
#include "SDFileCatalog.hpp"
#include <cstdint>
namespace esp_brookesia::apps {
class SDAudioPlayer final:public systems::phone::App {
public: static SDAudioPlayer *requestInstance(bool use_status_bar=false,bool use_navigation_bar=false); ~SDAudioPlayer() override=default;
protected: SDAudioPlayer(bool,bool);bool run() override;bool back() override;bool close() override;bool init() override;bool deinit() override;bool pause() override;bool resume() override;
private:
 enum class View{Info,Folders,Files}; static SDAudioPlayer *_instance; View _view=View::Info;
 std::vector<sd_catalog::Folder> _folders;size_t _folder=0,_file=0,_browse_folder=0,_highlight=0;
 bool _have_track=false;
 bool _paused=false,_muted=false,_exit_requested=false,_pending=false,_auto_next=false;
 char _number[5]{};uint8_t _number_len=0;alignas(4) uint16_t _clock_pixels[180*36]{};char _clock_last[9]{};
 lv_obj_t *_info_view=nullptr,*_list_view=nullptr,*_list_title=nullptr,*_station_list=nullptr,*_caption=nullptr,*_file_pos_label=nullptr,*_file_total_label=nullptr,*_folder_pos_label=nullptr,*_folder_total_label=nullptr,*_artist=nullptr,*_track=nullptr,*_album=nullptr,*_year=nullptr,*_folder_label=nullptr,*_file_label=nullptr,*_audio_info=nullptr,*_status_label=nullptr,*_time_label=nullptr,*_total_time_label=nullptr,*_progress=nullptr,*_volume_title=nullptr,*_volume_label=nullptr,*_volume_slider=nullptr,*_input_label=nullptr,*_view_button_label=nullptr,*_clock_canvas=nullptr,*_mute_label=nullptr,*_play_label=nullptr;
 lv_timer_t *_status_timer=nullptr;
 size_t count()const;void refresh_caption();void show_view(View);void render_rows();void highlight(size_t);void start_file(size_t,size_t);void next(int);void commit();void append_digit(char);void request_exit();void update_clock();
 static void view_event(lv_event_t*);static void station_row_event(lv_event_t*);static void keypad_event(lv_event_t*);static void volume_event(lv_event_t*);static void mute_event(lv_event_t*);static void playback_event(lv_event_t*);static void exit_event(lv_event_t*);static void status_timer_cb(lv_timer_t*);
};
}
