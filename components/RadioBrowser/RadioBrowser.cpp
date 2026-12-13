#include "RadioBrowser.hpp"
#include "BrowserFavorites.hpp"
#include "BrowserApi.hpp"
#include "BrowserSearchPresets.hpp"
#include "BrowserHeapInfo.hpp"
#include "BrowserLevelMeter.hpp"
#include "RadioTlsGuard.hpp"
#include "nvs.h"
#include "esp_timer.h"
#include "RadioEngine.hpp"
#include "RadioPcmPolicy.hpp"
#include "BrowserArtwork.hpp"
#include "OpenFmEngine.hpp"
#include "RadioServices.hpp"
#include "SDAudioEngine.hpp"
#include <algorithm>
#include <cctype>
#include "board.h"
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <ctime>
#include "esp_log.h"
#include "esp_heap_caps.h"
#include "RadioClockDigits.hpp"
#include "RadioWeatherIcon.hpp"

#ifdef ESP_UTILS_LOG_TAG
#undef ESP_UTILS_LOG_TAG
#endif
#define ESP_UTILS_LOG_TAG "BS:RadioBrowser"
#include "esp_lib_utils.h"

#include "img_app_radiobrowser.hpp"

namespace esp_brookesia::apps {
namespace { lv_obj_t *art_canvas=nullptr,*art_fallback=nullptr; uint16_t* art_pixels=nullptr;
void refresh_artwork(){if(!art_canvas||!art_fallback||!art_pixels)return;int r=browser_artwork::poll(art_pixels);if(r>0){lv_obj_add_flag(art_fallback,LV_OBJ_FLAG_HIDDEN);lv_obj_clear_flag(art_canvas,LV_OBJ_FLAG_HIDDEN);lv_obj_invalidate(art_canvas);}else if(r<0){lv_obj_add_flag(art_canvas,LV_OBJ_FLAG_HIDDEN);lv_obj_clear_flag(art_fallback,LV_OBJ_FLAG_HIDDEN);}} }

namespace {
void rb_mem(const char* stage){
    const auto ram=MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT;
    const auto dma=MALLOC_CAP_INTERNAL|MALLOC_CAP_DMA;
    ESP_LOGI("RADIO_BROWSER","[MEM] %s internal=%u largest=%u DMA=%u largest=%u PSRAM=%u",stage,
        (unsigned)heap_caps_get_free_size(ram),(unsigned)heap_caps_get_largest_free_block(ram),
        (unsigned)heap_caps_get_free_size(dma),(unsigned)heap_caps_get_largest_free_block(dma),
        (unsigned)heap_caps_get_free_size(MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT));
}
// Single existing diagnostic row. ASCII labels make width checking deterministic.
std::string artwork_seconds(uint32_t ms){
    char b[24];
    if(ms<1000)snprintf(b,sizeof(b),"%u.%02us",(unsigned)(ms/1000),(unsigned)(ms%1000/10));
    else snprintf(b,sizeof(b),"%u.%us",(unsigned)(ms/1000),(unsigned)(ms%1000/100));
    return b;
}
std::string artwork_count(uint32_t n,bool compact){
    if(!compact||n<1000)return std::to_string(n);
    if(n<1000000)return std::to_string(n/1000)+"k";
    return std::to_string(n/1000000)+"M";
}
void update_artwork_line(lv_obj_t* label,const std::string& session){
    if(!label)return;
    const auto d=browser_artwork::diagnostics();
    using browser_artwork::Phase;
    const char* color="A0B4C5";
    std::string status,short_status;
    const auto elapsed=artwork_seconds(d.last_ms);
    switch(d.phase){
    case Phase::Idle:status="--";break;
    case Phase::Wait:status="WAIT "+elapsed;break;
    case Phase::Search:color="FFA600";status=std::string("SEARCH ")+d.country+" "+elapsed;short_status=std::string(d.country)+"? "+elapsed;break;
    case Phase::Download:color="00BFFF";status="DOWNLOAD";short_status="DL";break;
    case Phase::Decode:color="C084FC";status="DECODE";break;
    case Phase::Track:color=d.score==100?"00FF7B":"9CFF29";status=std::string(d.country)+" "+std::to_string(d.score)+"% "+elapsed;break;
    case Phase::Artist:color="FFD700";status="ARTIST "+elapsed;short_status="A "+elapsed;break;
    case Phase::Cache:color="00FFFF";status="SD HIT "+elapsed;short_status="SD "+elapsed;break;
    case Phase::Missing:color="FF5050";status="NOT FOUND";short_status="NONE";break;
    case Phase::GuardRam:color="FFA600";status="GUARD RAM";short_status="G RAM";break;
    case Phase::GuardDma:color="FFA600";status="GUARD DMA";short_status="G DMA";break;
    case Phase::GuardBuf:color="FFA600";status="GUARD BUF";short_status="G BUF";break;
    case Phase::GuardWait:color="FFA600";status="GUARD WAIT";short_status="G WAIT";break;
    case Phase::GuardBusy:color="FFA600";status="GUARD BUSY";short_status="G BUSY";break;
    case Phase::GuardTls:color="FFA600";status="GUARD TLS";short_status="G TLS";break;
    case Phase::HttpError:color="FF0000";status="HTTP ERR";break;
    case Phase::Error:color="FF5050";status="ART ERR";break;
    }
    if(short_status.empty())short_status=status;
    const bool have_avg=d.tracks||d.artists;
    const auto avg=have_avg?artwork_seconds(d.average_ms):std::string("--");
    // Use actual LVGL font metrics, not fixed character counts. Recolor tags
    // do not occupy pixels. Only abbreviate this row if the full form won't fit.
    std::string plain,marked;
    auto add=[&](const std::string& text,const char* hex=nullptr){
        plain+=text;
        if(hex){marked+='#';marked+=hex;marked+=' ';marked+=text;marked+='#';}
        else marked+=text;
    };
    const auto width=lv_obj_get_content_width(label);
    const auto spacing=lv_obj_get_style_text_letter_space(label,LV_PART_MAIN);
    for(unsigned mode=0;mode<4;++mode){
        plain.clear();marked.clear();
        const bool compact=mode>=2;
        const auto n=[&](uint32_t x){return artwork_count(x,compact);};
        const char* sep=mode==0?" | ":"|";
        add((mode==0?"SESJA: ":mode==1?"SESJA ":"S:")+session);
        add(sep);
        add((mode==0?"ART: ":"ART:")+n(d.tracks+d.artists+d.sd)+"/"+n(d.total),"FFFFFF");
        add(" ");add("T:"+n(d.tracks),"00FF7B");
        add(" ");add("A:"+n(d.artists),"FFD700");
        add(" ");add("SD:"+n(d.sd),"00FFFF");
        add(" ");add("E:"+n(d.errors),"FF5050");
        add(sep);add(mode>=2?short_status:status,color);
        add(sep);add((mode==0?"AVG: ":"AVG:")+avg,"FF69B4");
        int32_t pixels=0;
        for(size_t j=0;j<plain.size();++j){
            const auto glyph=lv_font_get_glyph_width(&lv_font_montserrat_16,static_cast<uint8_t>(plain[j]),j+1<plain.size()?static_cast<uint8_t>(plain[j+1]):0);
            if(glyph>0)pixels+=glyph+spacing;
        }
        if(pixels>0)pixels-=spacing;
        if(width<=0||pixels<=width)break;
        if(mode==2){ // Last pass retains every field, using compact labels.
            if(d.phase==Phase::Search)short_status=std::string(d.country)+"?";
            else if(d.phase==Phase::Track)short_status=std::string(d.country)+std::to_string(d.score)+"% "+elapsed;
        }
    }
    if(marked!=lv_label_get_text(label))lv_label_set_text(label,marked.c_str());
}
// Only the existing MIN/SR row; no changes to buffering or TLS policy.
constexpr const char* diag_neutral="A0B4C5";
const char* diag_pcm_color(uint32_t ms){
    return ms>=400?"00FF7B":ms>=250?"9CFF29":ms>=120?"FFD700":ms>=50?"FFA600":"FF5050";
}
const char* diag_net_color(uint32_t percent){
    return percent>=50?"9CFF29":percent>=25?"FFD700":percent>=10?"FFA600":"FF5050";
}
const char* diag_pre_color(uint32_t initial,uint32_t target){
    if(!initial||!target)return diag_neutral;
    if(target==initial)return "00FF7B";
    if(target>=50)return "FF5050";
    return initial==10&&target==15?"FFD700":"FFA600";
}
const char* diag_sum_color(uint32_t ms){return ms>=2000?"FF69B4":ms>=1000?"FFD700":"FF5050";}
void update_buffer_line(lv_obj_t* label,const radio_engine::Info& i){
    if(!label)return;
    const bool pcm_valid=i.pcm_output_ready&&i.rate&&i.pcm_buffer_capacity;
    const bool min_valid=pcm_valid&&i.pcm_stats_valid;
    const bool pre_valid=i.buffer_capacity&&i.prebuffer_percent;
    // Same bitrate choice as TLS Guard. RX is throughput, not codec bitrate.
    const uint32_t bitrate=std::max(i.bitrate,i.declared_bitrate);
    const bool sum_valid=pcm_valid&&i.buffer_capacity&&bitrate;
    const uint32_t total=sum_valid?radio_pcm_policy::network_ms(i.buffer_bytes,bitrate)+i.pcm_buffer_ms:0U;
    const auto number=[](bool valid,uint32_t n){return valid?std::to_string(n):std::string("--");};
    char sum[24];
    if(sum_valid)snprintf(sum,sizeof(sum),"%u.%02u",(unsigned)(total/1000),(unsigned)(total%1000/10));
    else snprintf(sum,sizeof(sum),"--");
    const auto width=lv_obj_get_content_width(label);
    const auto spacing=lv_obj_get_style_text_letter_space(label,LV_PART_MAIN);
    std::string plain,marked;
    auto add=[&](const std::string& value,const char* hex=nullptr){
        plain+=value;
        if(hex){marked+='#';marked+=hex;marked+=' ';marked+=value;marked+='#';}
        else marked+=value;
    };
    for(unsigned mode=0;mode<4;++mode){
        plain.clear();marked.clear();
        const char* sep=mode<2?" | ":"|";
        const char* colon=mode<2?": ":mode==2?":":"";
        add(std::string("MIN/SR")+colon);
        add(number(i.buffer_stats_valid,i.buffer_min_percent),i.buffer_stats_valid?diag_net_color(i.buffer_min_percent):diag_neutral);
        add("/");
        add(number(i.buffer_stats_valid,i.buffer_avg_percent)+"%",i.buffer_stats_valid?diag_net_color(i.buffer_avg_percent):diag_neutral);
        add(sep);add(std::string("RX")+colon);
        add(number(i.network_sample_valid,i.network_kbps)+(mode==0?" kb/s":"k"),i.network_sample_valid?"00FFFF":diag_neutral);
        add(sep);add(std::string("PCM")+colon);
        add(number(pcm_valid,i.pcm_buffer_ms)+(mode==0?" ms":"ms"),pcm_valid?diag_pcm_color(i.pcm_buffer_ms):diag_neutral);
        add(sep);add(std::string("MIN")+colon);
        add(number(min_valid,i.pcm_buffer_min_ms)+(mode==0?" ms":"ms"),min_valid?diag_pcm_color(i.pcm_buffer_min_ms):diag_neutral);
        add(sep);add(std::string("PRE")+colon);
        add(number(pre_valid,i.prebuffer_percent)+"%",pre_valid?diag_pre_color(i.prebuffer_initial_percent,i.prebuffer_percent):diag_neutral);
        add(sep);add(std::string("SUM")+colon);
        add(std::string(sum)+"s",sum_valid?diag_sum_color(total):diag_neutral);
        int32_t pixels=0;
        for(size_t j=0;j<plain.size();++j){
            const auto glyph=lv_font_get_glyph_width(&lv_font_montserrat_16,static_cast<uint8_t>(plain[j]),j+1<plain.size()?static_cast<uint8_t>(plain[j+1]):0);
            if(glyph>0)pixels+=glyph+spacing;
        }
        if(pixels>0)pixels-=spacing;
        if(width<=0||pixels<=width)break;
    }
    if(marked!=lv_label_get_text(label))lv_label_set_text(label,marked.c_str());
}
}

RadioBrowser *RadioBrowser::_instance = nullptr;

RadioBrowser *RadioBrowser::requestInstance(bool use_status_bar, bool use_navigation_bar)
{
    if (_instance == nullptr) {
        _instance = new RadioBrowser(use_status_bar, use_navigation_bar);
    }
    return _instance;
}

RadioBrowser::RadioBrowser(bool use_status_bar, bool use_navigation_bar)
    : App("RadioBrowser", &img_app_radiobrowser, true, use_status_bar, use_navigation_bar)
{
}

bool RadioBrowser::init() { return true; }
bool RadioBrowser::deinit() { return close(); }
bool RadioBrowser::pause() {
    reset_meter();_recovery_resume=false;_recovery_resume_at=0;if(_owns_radio){cancel_search();browser_api::cancel();_click_uuid.clear();_pending=false;_paused=true;
        browser_artwork::stop();stop_engine_logged();radio_services::stop();_owns_radio=false;_suspended=true;}
    return true;
}
bool RadioBrowser::resume() {
    if(!_suspended)return true;
    if(radio_engine::running()||radio_services::running()||browser_api::busy()||browser_artwork::busy()||openfm_engine::is_running()||sd_engine::running()){
        ESP_LOGW("RADIO_BROWSER","Resume blocked: another media task still active; use EXIT");return false;
    }
    _suspended=false;_owns_radio=true;_paused=true;radio_services::start();radio_engine::mute(_muted);
    if(_play_label)lv_label_set_text(_play_label,LV_SYMBOL_PLAY);
    if(_status_label)lv_label_set_text(_status_label,"Pauza - nacisnij PLAY");
    return true;
}

bool RadioBrowser::run() {
    if(radio_engine::running()||radio_services::running()||browser_api::busy()||browser_artwork::busy()){ESP_LOGW("RADIO_BROWSER","Close the other radio app with EXIT first");return false;}
    _owns_radio=true;_suspended=false;_recovery_attempted=false;_recovery_resume=false;_recovery_resume_at=0;browser_api::clear();
    browser_artwork::reset_diagnostics();
    _active_favorite=false;_playing={};std::vector<browser_api::Station>().swap(_favorites);load_favorites();
    _search_pending=false;_search_launch_pending=false;_search_cancelled=false;_search_prepared=false;_mem_check_pending=false;_page_backup.clear();_page_history.clear();_quiet_since=0;_queued_query={};std::vector<unsigned>().swap(_page_offsets);_has_next=false;_last_query={};_saved_filter={};_click_uuid.clear();
    ESP_LOGI("RADIO_BROWSER","V0.1 FIX15 - Extended PSRAM & Memory Fragmentation Protection TEST");rb_mem("app open");
    _paused=false; _muted=false; _exit_requested=false; _pending=false;_fallback_attempted=false;_had_pcm=false;  
    _favorite_notice_active=false;_favorite_notice_started=0;
    _station=0; _highlight=0; _view=View::Info; _number_len=0; _number[0]=0; _clock_last[0]=0;_weather_icon_last.clear();
    radio_engine::mute(false); std::vector<browser_api::Station>().swap(_stations);
    _station_extent=nullptr;_station_first_row=0;_station_rows_updating=false;
    for(auto& row:_station_rows)row=nullptr;
    _ram_min=_dma_min=_largest_min=UINT32_MAX;_diag_sample=0;_diag_open=lv_tick_get();_api_ok=_api_fail=_api_raw=_api_skipped=_api_ms=_api_stack=0;_play_started=_first_pcm_ms=0;_api_note.clear();_stop_mem_pending=false;_art_was_busy=false;_art_cleanup_pending=false;reset_meter();
    _calendar_pages.clear(); _calendar_index=0; _calendar_active=false; _calendar_visible=false;
    // Do not contend for I2S0. Radio is stopped before SD playback starts.
    if(openfm_engine::is_running()) openfm_engine::stop();
    sd_engine::stop();
    lv_obj_t *screen = lv_scr_act();
    lv_obj_set_style_bg_color(screen, lv_color_hex(0x071426), 0);
    lv_obj_set_style_bg_opa(screen, LV_OPA_COVER, 0);

    lv_obj_t *root = lv_obj_create(screen);
    _player_root = root;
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
    _diag_view=nullptr;
    // Full-screen sibling, not a child of the left flex panel.
    _search_view = lv_obj_create(screen);
    lv_obj_set_size(_search_view,lv_pct(100),lv_pct(100));
    lv_obj_center(_search_view);
    lv_obj_set_style_bg_color(_search_view,lv_color_hex(0x10243B),0);
    lv_obj_set_style_bg_opa(_search_view,LV_OPA_COVER,0);
    lv_obj_set_style_border_width(_search_view,0,0);
    lv_obj_set_style_radius(_search_view,0,0);
    lv_obj_set_style_pad_all(_search_view,12,0);
    lv_obj_clear_flag(_search_view,LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(_search_view, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(_list_view, LV_OBJ_FLAG_HIDDEN);
    lv_obj_set_flex_flow(_list_view, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(_list_view, 6, 0);
    _list_title=lv_label_create(_list_view);
    lv_obj_set_style_text_font(_list_title,&lv_font_montserrat_16,0);
    lv_obj_set_style_text_color(_list_title,lv_color_hex(0x00FF7B),0);
    auto label=[&](int y,const char *t,uint32_t color,const lv_font_t *font,bool scroll=false){
        auto *o=lv_label_create(_info_view);lv_obj_set_width(o,lv_pct(100));lv_obj_set_style_text_color(o,lv_color_hex(color),0);lv_obj_set_style_text_font(o,font,0);
        if(scroll)lv_label_set_long_mode(o,LV_LABEL_LONG_SCROLL_CIRCULAR);
        lv_label_set_text(o,t);lv_obj_align(o,LV_ALIGN_TOP_LEFT,0,y);return o;};
    auto *heading=label(0,"RADIO BROWSER",0x00FF7B,&lv_font_montserrat_24);
    lv_obj_set_style_text_align(heading,LV_TEXT_ALIGN_CENTER,0);
    // Compact Hi-Fi indicators in the original second-line slot (y=37..70).
    auto make_indicator = [&](const char *caption, uint32_t color,
                              lv_obj_t *&value, lv_obj_t *&total, int x) {
        auto *box = lv_obj_create(_info_view);
        lv_obj_remove_style_all(box);
        lv_obj_set_size(box, 194, 32);
        lv_obj_set_style_bg_color(box, lv_color_hex(0x040C15), 0);
        lv_obj_set_style_bg_opa(box, LV_OPA_COVER, 0);
        lv_obj_set_style_border_color(box, lv_color_hex(0x426179), 0);
        lv_obj_set_style_border_width(box, 1, 0);
        lv_obj_set_style_radius(box, 2, 0);
        lv_obj_clear_flag(box, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);
        lv_obj_align(box, LV_ALIGN_TOP_LEFT, x, 37);

        auto *caption_bg = lv_obj_create(box);
        lv_obj_remove_style_all(caption_bg);
        lv_obj_set_size(caption_bg, 77, 30);
        lv_obj_set_style_bg_color(caption_bg, lv_color_hex(0x18354B), 0);
        lv_obj_set_style_bg_opa(caption_bg, LV_OPA_COVER, 0);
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
        lv_obj_set_width(value, 55);
        lv_obj_set_style_text_align(value, LV_TEXT_ALIGN_CENTER, 0);
        lv_label_set_text(value, "--");
        lv_obj_align(value, LV_ALIGN_LEFT_MID, 77, 0);

        total = lv_label_create(box);
        lv_obj_set_style_text_font(total, &lv_font_montserrat_16, 0);
        lv_obj_set_style_text_color(total, lv_color_hex(0xA0B4C5), 0);
        lv_obj_set_width(total, 60);
        lv_obj_set_style_text_align(total, LV_TEXT_ALIGN_CENTER, 0);
        lv_label_set_text(total, "/ --");
        lv_obj_align(total, LV_ALIGN_RIGHT_MID, 0, 0);
        return box;
    };
    auto *station_box=make_indicator("STACJA", 0x00FFFF, _station_pos_label, _station_total_label, 0);
    auto *bank_box=make_indicator("KRAJ", 0xFF69B4, _bank_pos_label, _bank_total_label, 194);
    lv_label_set_text(_bank_pos_label, "--");
    lv_label_set_text(_bank_total_label, "");
    // Reserved 128 x 128 artwork area. Use the existing app icon until
    // actual artwork is available and a bounded image decoder is integrated.
    auto *art=lv_obj_create(_info_view);
    lv_obj_remove_style_all(art);
    lv_obj_set_size(art,128,128);
    lv_obj_set_style_bg_color(art,lv_color_hex(0x040C15),0);
    lv_obj_set_style_bg_opa(art,LV_OPA_COVER,0);
    lv_obj_set_style_border_width(art,1,0);
    lv_obj_set_style_border_color(art,lv_color_hex(0x426179),0);
    lv_obj_clear_flag(art,LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);
    lv_obj_align(art,LV_ALIGN_TOP_RIGHT,0,0);
    auto *art_icon=lv_image_create(art);
    lv_image_set_src(art_icon,&img_app_radiobrowser);
    lv_obj_center(art_icon);
    art_fallback=art_icon;
    art_canvas=nullptr;
    art_pixels=static_cast<uint16_t*>(heap_caps_malloc(128*128*2,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT));
    if(art_pixels){
        art_canvas=lv_canvas_create(art);
        lv_canvas_set_buffer(art_canvas,art_pixels,128,128,LV_COLOR_FORMAT_RGB565);
        lv_obj_center(art_canvas);lv_obj_add_flag(art_canvas,LV_OBJ_FLAG_HIDDEN);
        lv_obj_clear_flag(art_canvas,LV_OBJ_FLAG_CLICKABLE);
        lv_obj_add_event_cb(art_canvas,[](lv_event_t* e){
            auto* p=static_cast<uint16_t*>(lv_event_get_user_data(e));
            if(art_pixels==p){art_pixels=nullptr;art_canvas=nullptr;}
            free(p);
        },LV_EVENT_DELETE,art_pixels);
    }else ESP_LOGW("RB_ARTWORK","[ARTWORK] Display PSRAM allocation failed");
    browser_artwork::stop();
    auto *station_caption=label(72,"NAZWA STACJI",0x00FFFF,&lv_font_montserrat_16);
    _station_label=label(91,"-",0xFFD700,&lv_font_montserrat_26,true);
    label(130,"WYKONAWCA",0x00FFFF,&lv_font_montserrat_16);
    _artist=label(149,"-",0xC4FF00,&lv_font_montserrat_24,true);
    label(184,"TYTUL UTWORU",0x00FFFF,&lv_font_montserrat_16);
    _track=label(203,"-",0xC4FF00,&lv_font_montserrat_24,true);
    _audio_info=label(236,"-- kb/s | -- Hz | -- bit",0xFF00FF,&lv_font_montserrat_22,true);
    _status_label=label(263,"Wybierz stacje lub filtry",0xFFA600,&lv_font_montserrat_22,true);
    label(290,"POGODA - PILA",0x00FFFF,&lv_font_montserrat_16);
    _weather_canvas=lv_canvas_create(_info_view);
    lv_canvas_set_buffer(_weather_canvas,_weather_pixels,48,48,LV_COLOR_FORMAT_RGB565);
    lv_obj_align(_weather_canvas,LV_ALIGN_TOP_LEFT,0,310);
    lv_obj_clear_flag(_weather_canvas,LV_OBJ_FLAG_CLICKABLE);
    radio_weather_icon::draw(_weather_pixels,"");
    _weather=label(310,"Pobieranie pogody...",0xFFFFFF,&lv_font_montserrat_22,true);
    _weather2=label(338,"-",0xB0C4DE,&lv_font_montserrat_16,true);
    lv_obj_set_x(_weather,60);lv_obj_set_x(_weather2,60);
    // Full-width calendar text; the viewport clips only the moving label.
    _date=label(365,"--",0xFFD700,&lv_font_montserrat_22,true);
    _calendar_view=lv_obj_create(_info_view);
    lv_obj_remove_style_all(_calendar_view);
    lv_obj_set_size(_calendar_view,lv_pct(100),24);
    lv_obj_align(_calendar_view,LV_ALIGN_TOP_LEFT,0,393);
    lv_obj_clear_flag(_calendar_view,LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_OVERFLOW_VISIBLE);
    _calendar=lv_label_create(_calendar_view);
    lv_obj_set_style_text_color(_calendar,lv_color_hex(0xFFFFFF),0);
    lv_obj_set_style_text_font(_calendar,&lv_font_montserrat_16,0);
    lv_obj_set_style_text_align(_calendar,LV_TEXT_ALIGN_LEFT,0);
    lv_label_set_long_mode(_calendar,LV_LABEL_LONG_CLIP);
    lv_obj_set_width(_calendar,LV_SIZE_CONTENT);
    lv_label_set_text(_calendar,"-");
    lv_obj_set_pos(_calendar,0,0);

    create_meter();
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
    lv_label_set_text(_caption, "WYBOR STACJI");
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
    // Absolute row positions + a transparent extent implement a virtual list.
    lv_obj_add_event_cb(_station_list,station_scroll_event,LV_EVENT_SCROLL,this);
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
    lv_obj_t *bank_plus = control("SZUKAJ", bank_plus_event, &_bank_plus_label);
    lv_obj_set_style_text_font(_bank_plus_label,&lv_font_montserrat_24,0);
    lv_obj_set_style_text_align(_bank_plus_label,LV_TEXT_ALIGN_CENTER,0);
    lv_obj_set_style_text_color(_bank_plus_label,lv_color_hex(0xFFD700),0);
    // Favorites management occupies only the left list view, not the info panel.
    _favorite_controls=lv_obj_create(_list_view);
    lv_obj_remove_style_all(_favorite_controls);
    lv_obj_set_size(_favorite_controls,lv_pct(100),42);
    lv_obj_clear_flag(_favorite_controls,LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_flex_flow(_favorite_controls,LV_FLEX_FLOW_ROW);
    lv_obj_set_style_pad_column(_favorite_controls,5,0);
    auto fav_action=[&](const char* text,lv_event_cb_t cb,uint32_t color){
        auto* b=lv_button_create(_favorite_controls);
        lv_obj_set_size(b,0,42);lv_obj_set_flex_grow(b,1);
        lv_obj_set_style_bg_color(b,lv_color_hex(0x183A58),0);
        auto* l=lv_label_create(b);lv_label_set_text(l,text);
        lv_obj_set_style_text_font(l,&lv_font_montserrat_16,0);
        lv_obj_set_style_text_color(l,lv_color_hex(color),0);lv_obj_center(l);
        lv_obj_add_event_cb(b,cb,LV_EVENT_CLICKED,this);
    };
    fav_action("USUN",favorite_delete_event,0xFF5050);
    fav_action(LV_SYMBOL_UP " GORA",favorite_up_event,0x00FFFF);
    fav_action(LV_SYMBOL_DOWN " DOL",favorite_down_event,0x00FFFF);
    fav_action("OK / PLAY",favorite_play_event,0x00FF7B);
    fav_action("POWROT",favorite_back_event,0xFFD700);
    lv_obj_add_flag(_favorite_controls,LV_OBJ_FLAG_HIDDEN);
    _page_controls=lv_obj_create(_list_view);lv_obj_remove_style_all(_page_controls);
    lv_obj_set_size(_page_controls,lv_pct(100),42);lv_obj_clear_flag(_page_controls,LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_flex_flow(_page_controls,LV_FLEX_FLOW_ROW);lv_obj_set_style_pad_column(_page_controls,5,0);
    auto page_action=[&](const char* text,lv_event_cb_t cb){
        auto* b=lv_button_create(_page_controls);lv_obj_set_size(b,0,42);lv_obj_set_flex_grow(b,1);
        lv_obj_set_style_bg_color(b,lv_color_hex(0x183A58),0);
        auto* l=lv_label_create(b);lv_label_set_text(l,text);lv_obj_set_style_text_font(l,&lv_font_montserrat_16,0);
        lv_obj_set_style_text_color(l,lv_color_hex(0x00FFFF),0);lv_obj_center(l);lv_obj_add_event_cb(b,cb,LV_EVENT_CLICKED,this);
    };
    page_action(LV_SYMBOL_LEFT " STRONA",previous_page_event);
    page_action("OK / PLAY",[](lv_event_t* e){auto*s=static_cast<RadioBrowser*>(lv_event_get_user_data(e));if(s&&s->_owns_radio&&!s->_exit_requested)s->commit();});
    page_action("STRONA " LV_SYMBOL_RIGHT,next_page_event);
    lv_obj_add_flag(_page_controls,LV_OBJ_FLAG_HIDDEN);
    // Form children created only when requested.
    for(auto& text:_filter_text)text.clear();
    for(auto& selected:_filter_selected)selected=0;
    _filter_checked=true;
    // New right row, directly below B-/B+ and above the original footer.
    auto* fav_row=lv_obj_create(right);lv_obj_remove_style_all(fav_row);
    lv_obj_set_size(fav_row,lv_pct(100),48);lv_obj_clear_flag(fav_row,LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_flex_flow(fav_row,LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(fav_row,LV_FLEX_ALIGN_SPACE_BETWEEN,LV_FLEX_ALIGN_END,LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_right(fav_row,5,0);lv_obj_set_style_pad_column(fav_row,5,0);
    auto* fav_view=lv_button_create(fav_row);lv_obj_set_size(fav_view,0,48);lv_obj_set_flex_grow(fav_view,1);
    lv_obj_set_style_pad_all(fav_view,2,0);
    lv_obj_set_style_bg_color(fav_view,lv_color_hex(0x183A58),0);
    _favorite_view_label=lv_label_create(fav_view);lv_label_set_text(_favorite_view_label,"LISTA\nULUBIONYCH");
    lv_obj_set_style_text_font(_favorite_view_label,&lv_font_montserrat_16,0);lv_obj_set_style_text_align(_favorite_view_label,LV_TEXT_ALIGN_CENTER,0);lv_obj_set_style_text_color(_favorite_view_label,lv_color_hex(0xFFD700),0);lv_obj_center(_favorite_view_label);
    lv_obj_add_event_cb(fav_view,favorite_view_event,LV_EVENT_CLICKED,this);
    _diag_button=lv_button_create(fav_row);lv_obj_set_size(_diag_button,142,48);lv_obj_set_style_pad_all(_diag_button,2,0);lv_obj_set_style_bg_color(_diag_button,lv_color_hex(0x183A58),0);
    auto* diag_label=lv_label_create(_diag_button);lv_label_set_text(diag_label,"DIAGNOSTYKA");lv_obj_set_style_text_font(diag_label,&lv_font_montserrat_16,0);lv_obj_set_style_text_color(diag_label,lv_color_hex(0xFFD700),0);lv_obj_center(diag_label);lv_obj_add_event_cb(_diag_button,diagnostics_event,LV_EVENT_CLICKED,this);
    auto* fav_add=lv_button_create(fav_row);lv_obj_set_size(fav_add,80,44);
    lv_obj_set_style_bg_color(fav_add,lv_color_hex(0x183A58),0);
    _favorite_add_label=lv_label_create(fav_add);lv_label_set_text(_favorite_add_label,"F+");
    lv_obj_set_style_text_font(_favorite_add_label,&lv_font_montserrat_24,0);lv_obj_set_style_text_color(_favorite_add_label,lv_color_hex(0xFFD700),0);lv_obj_center(_favorite_add_label);
    lv_obj_add_event_cb(fav_add,favorite_add_event,LV_EVENT_CLICKED,this);
    _favorite_notice=lv_label_create(right);lv_obj_set_width(_favorite_notice,lv_pct(100));
    lv_obj_set_style_text_font(_favorite_notice,&lv_font_montserrat_16,0);lv_obj_set_style_text_color(_favorite_notice,lv_color_hex(0xFFD700),0);
    lv_label_set_long_mode(_favorite_notice,LV_LABEL_LONG_CLIP);lv_label_set_text(_favorite_notice,"");
    lv_obj_add_flag(_favorite_notice,LV_OBJ_FLAG_IGNORE_LAYOUT);lv_obj_add_flag(fav_row,LV_OBJ_FLAG_IGNORE_LAYOUT);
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
    const int32_t station_width=std::max<int32_t>(1,lv_obj_get_content_width(_info_view)-138);
    // Keep both indicators adjacent, with a 10 px gap to the artwork.
    // Shrink only when the actual LVGL content width requires it.
    const int32_t indicator_width=std::min<int32_t>(194,station_width/2);
    lv_obj_set_width(station_box,indicator_width);
    lv_obj_set_width(bank_box,indicator_width);
    lv_obj_align(bank_box,LV_ALIGN_TOP_LEFT,indicator_width,37);
    lv_obj_set_width(_station_total_label,std::max<int32_t>(1,indicator_width-134));
    lv_obj_set_width(_bank_total_label,std::max<int32_t>(1,indicator_width-134));
    lv_obj_set_width(heading,indicator_width*2);
    lv_obj_set_width(station_caption,station_width);
    lv_obj_set_width(_station_label,station_width);
    const int32_t weather_width=std::max<int32_t>(1,lv_obj_get_content_width(_info_view)-60);
    lv_obj_set_width(_weather,weather_width);lv_obj_set_width(_weather2,weather_width);
    const int32_t key_w = (lv_obj_get_width(keypad) - 10 - 3 * 7) / 4;
    const int32_t key_h = (lv_obj_get_height(keypad) - 10 - 3 * 7) / 4;
    lv_obj_set_width(mute_button, key_w);
    lv_obj_set_width(play_button, key_w);
    lv_obj_set_width(bank_plus,2*key_w+7);
    lv_obj_set_width(fav_add,key_w);
    lv_obj_set_height(fav_view,48);
    lv_obj_set_height(controls, key_h);
    lv_obj_update_layout(root);
    // Anchor footer at the bottom of the right panel, independent of list/info.
    lv_obj_add_flag(footer, LV_OBJ_FLAG_IGNORE_LAYOUT);
    lv_obj_align(footer, LV_ALIGN_BOTTOM_MID, 0, 0);
    lv_obj_add_flag(fav_row,LV_OBJ_FLAG_IGNORE_LAYOUT);lv_obj_align(fav_row,LV_ALIGN_BOTTOM_MID,0,-54);
    lv_obj_add_flag(_favorite_notice,LV_OBJ_FLAG_IGNORE_LAYOUT);lv_obj_align(_favorite_notice,LV_ALIGN_BOTTOM_MID,0,-108);
    update_clock();
    _status_timer=lv_timer_create(status_timer_cb,250,this);
    _calendar_timer=lv_timer_create(calendar_timer_cb,40,this);
    _meter_timer=lv_timer_create(meter_timer_cb,50,this);
    radio_services::start();
    refresh_indicators();
    if(!radio_services::running())lv_label_set_text(_status_label,"Blad zadania pogody/kalendarza");
    // Start on the player; SZUKAJ opens the complete search form.
    show_view(View::Info);
    rb_mem("GUI ready");
    return true;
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
static void set_text(lv_obj_t *label,const std::string &text){if(!label)return;const auto visible=display_text(text);if(visible!=lv_label_get_text(label))lv_label_set_text(label,visible.c_str());}
size_t RadioBrowser::count() const { return _stations.size(); }
size_t RadioBrowser::list_count() const {return _view==View::Favorites?_favorites.size():count();}
const browser_api::Station* RadioBrowser::active_station() const {
    return _playing.url.empty()?nullptr:&_playing;
}
size_t RadioBrowser::result_index() const {
    const auto* active=active_station();
    if(active)for(size_t i=0;i<_stations.size();++i)if(browser_api::same(*active,_stations[i]))return i;
    return _stations.size();
}
size_t RadioBrowser::favorite_index() const {
    const auto* active=active_station();
    if(active)for(size_t i=0;i<_favorites.size();++i)if(browser_api::same(*active,_favorites[i]))return i;
    return _favorites.size();
}
void RadioBrowser::favorite_notice(const std::string& text,const char* category){
    set_text(_favorite_notice,text);
    _favorite_notice_started=lv_tick_get();
    _favorite_notice_active=!text.empty();
    ESP_LOGI("RADIO_BROWSER","[%s] %s",category,text.c_str());
}
void RadioBrowser::update_ui_timeouts(uint32_t now){
    if(_favorite_notice_active && now-_favorite_notice_started>=UI_TIMEOUT_MS){
        _favorite_notice_active=false;
        set_text(_favorite_notice,"");
    }
}
void RadioBrowser::load_favorites(){
    _favorites_loaded=false;
    nvs_handle_t h;auto e=nvs_open("rb_favorites",NVS_READONLY,&h);
    if(e==ESP_ERR_NVS_NOT_FOUND){_favorites_loaded=true;return;}
    if(e!=ESP_OK){ESP_LOGW("RADIO_BROWSER","[FAVORITES] open error %s",esp_err_to_name(e));return;}
    size_t n=0;e=nvs_get_blob(h,"list",nullptr,&n);
    if(e==ESP_ERR_NVS_NOT_FOUND)_favorites_loaded=true;
    else if(e==ESP_OK&&n>=5&&n<=browser_favorites::blob_limit){
        std::vector<uint8_t> data(n);e=nvs_get_blob(h,"list",data.data(),&n);
        _favorites_loaded=e==ESP_OK&&browser_favorites::decode(data,_favorites);
    }
    nvs_close(h);ESP_LOGI("RADIO_BROWSER","[FAVORITES] loaded=%u valid=%d",(unsigned)_favorites.size(),int(_favorites_loaded));
}
bool RadioBrowser::save_favorites(const std::vector<browser_api::Station>& list){
    if(!_favorites_loaded){favorite_notice("Blad odczytu NVS - zapis zablokowany");return false;}
    std::vector<uint8_t> data;
    if(!browser_favorites::encode(list,data)){favorite_notice("Za dluga nazwa, URL lub lista");return false;}
    nvs_handle_t h;auto e=nvs_open("rb_favorites",NVS_READWRITE,&h);
    if(e==ESP_OK){e=nvs_set_blob(h,"list",data.data(),data.size());if(e==ESP_OK)e=nvs_commit(h);nvs_close(h);}
    if(e!=ESP_OK){favorite_notice(std::string("Blad zapisu NVS: ")+esp_err_to_name(e));return false;}
    return true;
}
void RadioBrowser::add_favorite(){
    if(_search_pending&&_view==View::Stations){favorite_notice("Poczekaj na wyniki","API");return;}
    const auto* candidate=(_view==View::Stations&&_highlight<_stations.size())?&_stations[_highlight]:active_station();
    if(_view==View::Favorites&&_highlight<_favorites.size())candidate=&_favorites[_highlight];
    if(!candidate){favorite_notice("Brak wybranej stacji");return;}
    auto list=_favorites;bool updated=false;size_t index=list.size();
    for(size_t i=0;i<list.size();++i){if(!browser_api::same(list[i],*candidate))continue;
        if(list[i].uuid==candidate->uuid&&list[i].url!=candidate->url){
            // F+ on a fresh result explicitly updates the stored URL.
            if(std::any_of(list.begin(),list.end(),[&](const browser_api::Station& old){return &old!=&list[i]&&old.url==candidate->url;})){favorite_notice("Duplikat URL");return;}
            list[i]=*candidate;updated=true;index=i;break;
        }
        favorite_notice("Stacja juz w ulubionych");return;
    }
    if(!updated){if(list.size()>=browser_favorites::limit){favorite_notice("Lista pelna (99)");return;}list.push_back(*candidate);}
    if(!save_favorites(list))return;
    _favorites.swap(list);favorite_notice(updated?"Zaktualizowano adres stacji":"Dodano do ulubionych: "+std::to_string(_favorites.size()));
    refresh_indicators();if(_view==View::Favorites){refresh_caption();set_text(_list_title,"LISTA ULUBIONYCH | "+std::to_string(_favorites.size())+"/99");render_rows();highlight(index);}
}
void RadioBrowser::edit_favorite(int step){
    if(_view!=View::Favorites||_highlight>=_favorites.size())return;
    auto list=_favorites;size_t index=_highlight;
    if(!step){list.erase(list.begin()+index);if(index>=list.size()&&index)--index;}
    else if(step<0&&index){std::swap(list[index],list[index-1]);--index;}
    else if(step>0&&index+1<list.size()){std::swap(list[index],list[index+1]);++index;}
    else return;
    if(!save_favorites(list))return;
    _favorites.swap(list);_number_len=0;_number[0]=0;refresh_caption();refresh_indicators();set_text(_list_title,"LISTA ULUBIONYCH | "+std::to_string(_favorites.size())+"/99");render_rows();highlight(index);
    favorite_notice(step?"Zapisano kolejnosc":"Usunieto z ulubionych");
}
void RadioBrowser::favorite_add_event(lv_event_t* e){auto*s=static_cast<RadioBrowser*>(lv_event_get_user_data(e));if(s&&s->_owns_radio&&!s->_exit_requested)s->add_favorite();}
void RadioBrowser::favorite_view_event(lv_event_t* e){auto*s=static_cast<RadioBrowser*>(lv_event_get_user_data(e));if(s&&s->_owns_radio&&!s->_exit_requested)s->show_view(s->_view==View::Favorites?View::Info:View::Favorites);}
void RadioBrowser::favorite_delete_event(lv_event_t* e){auto*s=static_cast<RadioBrowser*>(lv_event_get_user_data(e));if(s&&s->_owns_radio&&!s->_exit_requested)s->edit_favorite(0);}
void RadioBrowser::favorite_up_event(lv_event_t* e){auto*s=static_cast<RadioBrowser*>(lv_event_get_user_data(e));if(s&&s->_owns_radio&&!s->_exit_requested)s->edit_favorite(-1);}
void RadioBrowser::favorite_down_event(lv_event_t* e){auto*s=static_cast<RadioBrowser*>(lv_event_get_user_data(e));if(s&&s->_owns_radio&&!s->_exit_requested)s->edit_favorite(1);}
void RadioBrowser::favorite_play_event(lv_event_t* e){auto*s=static_cast<RadioBrowser*>(lv_event_get_user_data(e));if(s&&!s->_exit_requested&&s->_view==View::Favorites)s->commit();}
void RadioBrowser::favorite_back_event(lv_event_t* e){auto*s=static_cast<RadioBrowser*>(lv_event_get_user_data(e));if(s&&!s->_exit_requested&&s->_view==View::Favorites)s->show_view(View::Info);}
void RadioBrowser::refresh_indicators(){
    const auto* a=active_station();const auto n=_active_favorite?favorite_index():result_index();const auto total=_active_favorite?_favorites.size():_stations.size();
    set_text(_station_pos_label,a&&n<total?std::to_string(n+1):"--");
    set_text(_station_total_label,"/ "+std::to_string(total));
    set_text(_bank_pos_label,a&&!a->country.empty()?a->country:"--");
    set_text(_bank_total_label,_active_favorite?"F":"WYN");
}
void RadioBrowser::refresh_caption(){
    if(_view==View::Diagnostics)set_text(_caption,"RADIO BROWSER | DIAGNOSTYKA");
    else if(_view==View::Search)set_text(_caption,"RADIO BROWSER | SZUKAJ");
    else if(_view==View::Favorites||((_view==View::Info||_view==View::Diagnostics)&&_active_favorite))set_text(_caption,"ULUBIONE | "+std::to_string(_favorites.size())+"/99");
    else set_text(_caption,"WYBOR STACJI | 1-"+std::to_string(count()));
}
void RadioBrowser::create_diagnostics(){
    if(_diag_view)return;
    rb_mem("before diagnostics create");
    _diag_view=lv_obj_create(lv_obj_get_parent(_info_view));
    lv_obj_set_size(_diag_view,lv_pct(100),lv_pct(100));
    lv_obj_set_style_bg_opa(_diag_view,LV_OPA_TRANSP,0);
    lv_obj_set_style_border_width(_diag_view,0,0);
    lv_obj_set_style_pad_all(_diag_view,0,0);
    lv_obj_align(_diag_view,LV_ALIGN_TOP_LEFT,0,0);
    lv_obj_set_scroll_dir(_diag_view,LV_DIR_VER);
    lv_obj_set_scrollbar_mode(_diag_view,LV_SCROLLBAR_MODE_AUTO);
    lv_obj_add_flag(_diag_view,LV_OBJ_FLAG_SCROLLABLE);
    // Dedicated scrollable diagnostic view. No HLS counters: this engine is HTTP/ICY.
    auto dl=[&](int y,const char* t,uint32_t color=0xB0C4DE,const lv_font_t* font=&lv_font_montserrat_16){
        auto* o=lv_label_create(_diag_view);lv_obj_set_width(o,lv_pct(100));lv_obj_set_style_text_font(o,font,0);lv_obj_set_style_text_color(o,lv_color_hex(color),0);lv_label_set_long_mode(o,LV_LABEL_LONG_CLIP);lv_label_set_text(o,t);lv_obj_set_pos(o,0,y);return o;};
    dl(0,"RadioBrowser | DIAGNOSTYKA",0x00FF7B,&lv_font_montserrat_24);
    _diag_station=dl(30,"-",0xFFD700);lv_label_set_long_mode(_diag_station,LV_LABEL_LONG_SCROLL_CIRCULAR);
    dl(51,"01 | TRANSMISJA HTTP / ICY",0x00FFFF);
    _diag_state=dl(70,"STATUS: --");
    _url_view=lv_obj_create(_diag_view);
    lv_obj_remove_style_all(_url_view);
    lv_obj_set_size(_url_view,lv_pct(100),20);
    lv_obj_align(_url_view,LV_ALIGN_TOP_LEFT,0,89);
    lv_obj_clear_flag(_url_view,LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_OVERFLOW_VISIBLE);
    _diag_url=lv_label_create(_url_view);
    lv_obj_set_style_text_color(_diag_url,lv_color_hex(0xB0C4DE),0);
    lv_obj_set_style_text_font(_diag_url,&lv_font_montserrat_16,0);
    lv_obj_set_style_text_align(_diag_url,LV_TEXT_ALIGN_LEFT,0);
    lv_label_set_long_mode(_diag_url,LV_LABEL_LONG_CLIP);
    lv_obj_set_width(_diag_url,LV_SIZE_CONTENT);
    lv_label_set_text(_diag_url,"URL: --");
    lv_obj_set_pos(_diag_url,0,0);
    _url_visible=false;
    _diag_errors=dl(110,"HTTP -- | R:0 | P:0");lv_label_set_long_mode(_diag_errors,LV_LABEL_LONG_SCROLL_CIRCULAR);
    dl(129,"02 | BUFOROWANIE I STABILNOSC",0x00FFFF);
    _diag_buffer=dl(148,"BUF: --",0x9CFF29);
    _diag_session=dl(167,"MIN/SR: -- | RX: -- | PCM: -- | PRE: -- | SUM: --");lv_label_set_recolor(_diag_session,true);
    _diag_pcm=dl(186,"PCM: -- | MIN/AVG: --");
    dl(205,"03 | AUDIO / I2S0 / PCM5102A",0xFF5050);
    _diag_audio=dl(224,"--",0xFF5050,&lv_font_montserrat_22);
    dl(251,"I2S0 MASTER | stereo 16 bit | DMA 8 x 256");
    _diag_levels=dl(270,"RMS150 dBFS L: -- | R: --");
    dl(289,"04 | RADIO BROWSER API / KATALOG",0xFFD700);
    _diag_api=dl(308,"API: --");
    _diag_api_result=dl(327,"WYNIKI: --");
    dl(346,"05 | PAMIEC / FREERTOS",0x9CFF29);
    _diag_ram=dl(365,"RAM: -- | PSRAM: --");
    _diag_dma=dl(384,"DMA: -- | LARGEST: --");
    _diag_min=dl(403,"MIN RAM / DMA / BLOK: --");
    dl(422,"06 | CZAS PRACY / METADANE / ARTWORK",0xFF69B4);
    _diag_uptime=dl(441,"UPTIME: -- | AUDIO: --");
    _diag_meta=dl(460,"ICY: --");lv_label_set_long_mode(_diag_meta,LV_LABEL_LONG_SCROLL_CIRCULAR);
    _diag_times=dl(479,"SESJA: --");lv_label_set_recolor(_diag_times,true);
    _diag_start=dl(498,"START PCM: --");
    _diag_stack=dl(517,"STACK API: --");
    _diag_api_note=dl(536,"OSTATNIE API: --");lv_label_set_long_mode(_diag_api_note,LV_LABEL_LONG_SCROLL_CIRCULAR);
    rb_mem("after diagnostics create");
}
void RadioBrowser::release_diagnostics(){
    if(!_diag_view)return;
    rb_mem("before diagnostics release");
    lv_obj_delete(_diag_view);_diag_view=nullptr;
    clear_diagnostic_handles();
    rb_mem("after diagnostics release");
}
void RadioBrowser::clear_diagnostic_handles(){
    _diag_station=_diag_state=_diag_audio=_diag_pcm=_diag_api=_diag_api_result=_diag_ram=_diag_dma=_diag_min=_diag_uptime=_diag_meta=_diag_levels=_diag_api_note=_diag_stack=_diag_start=nullptr;
    _diag_url=_diag_buffer=_diag_errors=_diag_session=_diag_times=_url_view=nullptr;
    _url_visible=false;
}

void RadioBrowser::show_view(View view){
    hide_keyboard();_view=view;_number_len=0;_number[0]=0;lv_obj_set_style_text_color(_input_label,lv_color_hex(0x00FFFF),0);refresh_caption();
    const bool fav=view==View::Favorites,stations=view==View::Stations;
    set_text(_favorite_view_label,fav?"POWROT\nDO RADIA":"LISTA\nULUBIONYCH");
    set_text(_view_button_label,stations?"ODTWARZANIE / INFO":"LISTA STACJI");
    if(_diag_view){lv_obj_add_flag(_diag_view,LV_OBJ_FLAG_HIDDEN);}
    lv_obj_set_style_bg_color(_diag_button,lv_color_hex(view==View::Diagnostics?0x087FAF:0x183A58),0);
    lv_obj_add_flag(_info_view,LV_OBJ_FLAG_HIDDEN);lv_obj_add_flag(_list_view,LV_OBJ_FLAG_HIDDEN);lv_obj_add_flag(_search_view,LV_OBJ_FLAG_HIDDEN);
    if(fav)lv_obj_clear_flag(_favorite_controls,LV_OBJ_FLAG_HIDDEN);else lv_obj_add_flag(_favorite_controls,LV_OBJ_FLAG_HIDDEN);
    if(stations)lv_obj_clear_flag(_page_controls,LV_OBJ_FLAG_HIDDEN);else lv_obj_add_flag(_page_controls,LV_OBJ_FLAG_HIDDEN);
    lv_obj_set_height(_station_list,440);
    if(view==View::Search){
        if(!_search_name)create_search_view();
        browser_artwork::pause_for_catalog();
        lv_obj_add_flag(_player_root,LV_OBJ_FLAG_HIDDEN);
        lv_obj_clear_flag(_search_view,LV_OBJ_FLAG_HIDDEN);
        lv_obj_move_foreground(_search_view);
        set_text(_input_label,"?");return;
    }
    lv_obj_clear_flag(_player_root,LV_OBJ_FLAG_HIDDEN);
    if(view==View::Diagnostics){create_diagnostics();lv_obj_clear_flag(_diag_view,LV_OBJ_FLAG_HIDDEN);const auto n=_active_favorite?favorite_index():result_index();const auto total=_active_favorite?_favorites.size():count();set_text(_input_label,active_station()&&n<total?std::to_string(n+1):"-");refresh_diagnostics(radio_engine::info());return;}
    if(view==View::Info){ensure_meter_canvas();lv_obj_clear_flag(_info_view,LV_OBJ_FLAG_HIDDEN);const auto n=_active_favorite?favorite_index():result_index();const auto total=_active_favorite?_favorites.size():count();set_text(_input_label,active_station()&&n<total?std::to_string(n+1):"-");return;}
    lv_obj_clear_flag(_list_view,LV_OBJ_FLAG_HIDDEN);
    set_text(_list_title,fav?"LISTA ULUBIONYCH | "+std::to_string(_favorites.size())+"/99":(_search_pending?"API | SZUKAM STR. "+std::to_string(_queued_query.page+1):("WYNIKI | STR. "+std::to_string(_last_query.page+1)+" | "+std::to_string(count())+" STACJI"+(_has_next?" >>":""))));
    const auto n=fav?favorite_index():result_index();_highlight=n<list_count()?n:0;render_rows();highlight(_highlight);
}
namespace {
constexpr unsigned rates[]={0,64,96,128,160,192,256,320,500,700,1000,1500,2000,3000,5000,10000};
constexpr const char* codecs[]={"","MP3","AAC","AAC+","FLAC","OGG","VORBIS","OPUS"};
constexpr const char* countries[]={"","PL","DE","GB","US","IT","FR","NL","ES","CZ","SK","AT","CH","BE","SE","NO","FI","DK","CA","AU","BR","JP"};
constexpr const char* tags[]={"","80s","90s","70s","italo disco","dance","eurodance","disco","pop","rock","classic rock","jazz","classical","blues","chillout","trance","house","news","talk","ambient","smooth jazz","soul","funk","reggae","metal","country","techno","progressive rock","60s","2000s","soundtrack"};
}
void RadioBrowser::create_search_view(){
    // LCD 1024x600, usable area 1000x576. Header remains above keyboard.
    auto* v=_search_view;
    auto row=[&](int y,int height){
        auto* r=lv_obj_create(v);lv_obj_remove_style_all(r);lv_obj_set_size(r,lv_pct(100),height);lv_obj_set_pos(r,0,y);
        lv_obj_clear_flag(r,LV_OBJ_FLAG_SCROLLABLE);lv_obj_set_flex_flow(r,LV_FLEX_FLOW_ROW);lv_obj_set_style_pad_column(r,10,0);
        lv_obj_set_flex_align(r,LV_FLEX_ALIGN_START,LV_FLEX_ALIGN_CENTER,LV_FLEX_ALIGN_CENTER);return r;
    };
    auto action=[&](lv_obj_t* r,const char* text,lv_event_cb_t cb,uint32_t color){
        auto* b=lv_button_create(r);lv_obj_set_size(b,0,lv_pct(100));lv_obj_set_flex_grow(b,1);
        lv_obj_set_style_bg_color(b,lv_color_hex(0x183A58),0);lv_obj_set_style_bg_color(b,lv_color_hex(0x087FAF),LV_STATE_PRESSED);
        lv_obj_set_style_border_color(b,lv_color_hex(0x28799A),0);lv_obj_set_style_border_width(b,1,0);lv_obj_set_style_radius(b,6,0);lv_obj_set_style_pad_all(b,2,0);
        auto* l=lv_label_create(b);lv_label_set_text(l,text);lv_obj_set_style_text_font(l,&lv_font_montserrat_22,0);lv_obj_set_style_text_color(l,lv_color_hex(color),0);lv_obj_center(l);
        lv_obj_add_event_cb(b,cb,LV_EVENT_CLICKED,this);return b;
    };
    auto text=[&](lv_obj_t* r,const char* label,int w){auto* l=lv_label_create(r);lv_label_set_text(l,label);lv_obj_set_width(l,w);lv_obj_set_style_text_font(l,&lv_font_montserrat_22,0);lv_obj_set_style_text_color(l,lv_color_hex(0x00FFFF),0);return l;};
    auto input=[&](lv_obj_t* r,const char* placeholder,unsigned limit,int width=0){
        auto* a=lv_textarea_create(r);lv_textarea_set_one_line(a,true);
        lv_obj_set_size(a,width,lv_pct(100));if(!width)lv_obj_set_flex_grow(a,1);lv_textarea_set_max_length(a,limit);lv_textarea_set_placeholder_text(a,placeholder);
        lv_obj_set_style_bg_color(a,lv_color_hex(0x071426),0);lv_obj_set_style_border_color(a,lv_color_hex(0x28799A),0);
        lv_obj_set_style_text_color(a,lv_color_hex(0xFFFFFF),0);lv_obj_set_style_text_font(a,&lv_font_montserrat_22,0);
        lv_obj_set_style_pad_all(a,10,0);lv_obj_set_style_radius(a,5,0);
        lv_obj_add_event_cb(a,text_input_event,LV_EVENT_CLICKED,this);return a;
    };
    auto drop=[&](lv_obj_t* r,const char* options,int width=0){
        auto* d=lv_dropdown_create(r);lv_dropdown_set_options(d,options);lv_obj_set_size(d,width,lv_pct(100));if(!width)lv_obj_set_flex_grow(d,1);
        lv_obj_set_style_bg_color(d,lv_color_hex(0x183A58),0);lv_obj_set_style_border_color(d,lv_color_hex(0x28799A),0);
        lv_obj_set_style_text_color(d,lv_color_hex(0xFFFFFF),0);lv_obj_set_style_text_font(d,&lv_font_montserrat_22,0);lv_obj_set_style_pad_all(d,10,0);lv_obj_set_style_radius(d,5,0);
        auto* list=lv_dropdown_get_list(d);
        if(list){lv_obj_set_style_text_font(list,&lv_font_montserrat_22,0);lv_obj_set_style_pad_row(list,12,0);lv_obj_set_style_max_height(list,300,0);}
        return d;
    };
    auto* header=row(0,46);
    auto* heading=text(header,"RADIO BROWSER | SZUKAJ",0);
    lv_obj_set_flex_grow(heading,2);
    lv_obj_set_style_text_font(heading,&lv_font_montserrat_24,0);
    lv_label_set_long_mode(heading,LV_LABEL_LONG_CLIP);
    lv_obj_set_style_text_color(heading,lv_color_hex(0x00FF7B),0);
    action(header,LV_SYMBOL_LEFT " POWROT DO RADIA",search_back_event,0x00FFFF);
    auto* presets=row(50,42);
    action(presets,"TOP",preset_event,0xFFD700);action(presets,"POLSKA",preset_event,0xFFD700);action(presets,"HI-FI",preset_event,0xFFD700);action(presets,"FLAC",preset_event,0xFFD700);action(presets,"TRENDY",preset_event,0xFFD700);
    auto* genres=row(96,42);
    for(unsigned i=5;i<sizeof(rb_search::presets)/sizeof(rb_search::presets[0]);++i)action(genres,rb_search::presets[i].label,genre_quick_event,0xFFD700);
    auto* name=row(144,44);text(name,"NAZWA",125);_search_name=input(name,"np. Radio ZET",128);
    auto* genre=row(192,44);text(genre,"GATUNEK",125);_search_tag=input(genre,"np. italo disco",96);
    _search_tag_choice=drop(genre,"GATUNKI\n80s\n90s\n70s\nItalo Disco\nDance\nEurodance\nDisco\nPop\nRock\nClassic Rock\nJazz\nClassical\nBlues\nChillout\nTrance\nHouse\nNews\nTalk\nAmbient\nSmooth Jazz\nSoul\nFunk\nReggae\nMetal\nCountry\nTechno\nProgressive Rock\n60s\n2000s\nSoundtrack",280);
    lv_obj_add_event_cb(_search_tag_choice,tag_preset_event,LV_EVENT_VALUE_CHANGED,this);
    auto* country=row(240,44);text(country,"KRAJ",125);_search_country=input(country,"ISO",2,90);
    _search_country_choice=drop(country,"KRAJE\nPolska PL\nNiemcy DE\nW. Brytania GB\nUSA US\nWlochy IT\nFrancja FR\nHolandia NL\nHiszpania ES\nCzechy CZ\nSlowacja SK\nAustria AT\nSzwajcaria CH\nBelgia BE\nSzwecja SE\nNorwegia NO\nFinlandia FI\nDania DK\nKanada CA\nAustralia AU\nBrazylia BR\nJaponia JP",260);
    lv_obj_add_event_cb(_search_country_choice,country_preset_event,LV_EVENT_VALUE_CHANGED,this);
    _search_language=input(country,"Jezyk (np. polish)",40);
    auto* cs=row(288,44);_search_codec=drop(cs,"KODEK: DOWOLNY\nMP3\nAAC\nAAC+\nFLAC\nOGG\nVORBIS\nOPUS");_search_sort=drop(cs,"SORT: POPULARNE\nBITRATE malejaco\nNAZWA A-Z\nGLOSY\nTRENDY");
    auto* br=row(336,44);
    std::string min="MIN: DOWOLNY",max="MAX: DOWOLNY";
    for(size_t i=1;i<sizeof(rates)/sizeof(rates[0]);++i){min+="\nMIN "+std::to_string(rates[i])+" kb/s";max+="\nMAX "+std::to_string(rates[i])+" kb/s";}
    _search_min=drop(br,min.c_str());_search_max=drop(br,max.c_str());
    _search_hide=lv_checkbox_create(v);lv_checkbox_set_text(_search_hide,"Tylko stacje sprawdzone przez API");lv_obj_set_pos(_search_hide,0,386);
    lv_obj_set_style_text_font(_search_hide,&lv_font_montserrat_22,0);lv_obj_set_style_text_color(_search_hide,lv_color_hex(0xB0C4DE),0);lv_obj_add_state(_search_hide,LV_STATE_CHECKED);
    auto* buttons=row(422,48);action(buttons,"SZUKAJ",search_event,0x00FF7B);action(buttons,"WYCZYSC",reset_event,0xFFD700);
    _search_status=lv_label_create(v);lv_obj_set_width(_search_status,lv_pct(100));lv_obj_set_pos(_search_status,0,478);lv_obj_set_height(_search_status,96);
    lv_obj_set_style_text_font(_search_status,&lv_font_montserrat_16,0);lv_obj_set_style_text_color(_search_status,lv_color_hex(0xB0C4DE),0);
    lv_label_set_long_mode(_search_status,LV_LABEL_LONG_WRAP);lv_label_set_text(_search_status,"Wybierz filtry lub wpisz nazwe. Puste pola: wszystkie stacje.\nKraj: kod ISO (PL, DE, JP). Strony po maks. 99 pozycji.");
    lv_obj_t* fields[]={_search_name,_search_tag,_search_country,_search_language};
    lv_obj_t* choices[]={_search_country_choice,_search_tag_choice,_search_codec,_search_sort,_search_min,_search_max};
    for(unsigned i=0;i<6;++i)lv_dropdown_set_selected(choices[i],_filter_selected[i]);
    for(unsigned i=0;i<4;++i)lv_textarea_set_text(fields[i],_filter_text[i].c_str());
    if(!_filter_checked)lv_obj_remove_state(_search_hide,LV_STATE_CHECKED);
    for(auto* field:fields)lv_obj_add_event_cb(field,filter_changed_event,LV_EVENT_VALUE_CHANGED,this);
    for(auto* dd:{_search_codec,_search_sort,_search_min,_search_max,_search_hide})lv_obj_add_event_cb(dd,filter_changed_event,LV_EVENT_VALUE_CHANGED,this);
    refresh_filter_info();
}
void RadioBrowser::release_search_form(){
    if(!_search_view||!_search_name)return;
    rb_mem("before form release");
    hide_keyboard();
    lv_obj_t* fields[]={_search_name,_search_tag,_search_country,_search_language};
    lv_obj_t* choices[]={_search_country_choice,_search_tag_choice,_search_codec,_search_sort,_search_min,_search_max};
    for(unsigned i=0;i<4;++i)_filter_text[i]=lv_textarea_get_text(fields[i]);
    for(unsigned i=0;i<6;++i)_filter_selected[i]=lv_dropdown_get_selected(choices[i]);
    _filter_checked=lv_obj_has_state(_search_hide,LV_STATE_CHECKED);
    lv_obj_clean(_search_view);
    _search_name=_search_tag=_search_country=_search_language=_search_codec=_search_min=_search_max=_search_sort=_search_hide=_search_keyboard=_search_status=_search_country_choice=_search_tag_choice=nullptr;
    rb_mem("after form release");
}
void RadioBrowser::create_keyboard(){
    if(_search_keyboard)return;
    auto* v=_search_view;
    _search_keyboard=lv_keyboard_create(v);lv_obj_set_size(_search_keyboard,lv_pct(100),282);lv_obj_align(_search_keyboard,LV_ALIGN_BOTTOM_MID,0,0);
    lv_keyboard_set_mode(_search_keyboard,LV_KEYBOARD_MODE_TEXT_LOWER);
    lv_obj_set_style_bg_color(_search_keyboard,lv_color_hex(0x071426),LV_PART_MAIN);lv_obj_set_style_bg_color(_search_keyboard,lv_color_hex(0x183A58),LV_PART_ITEMS);
    lv_obj_set_style_pad_row(_search_keyboard,6,LV_PART_MAIN);lv_obj_set_style_pad_column(_search_keyboard,6,LV_PART_MAIN);
    lv_obj_set_style_text_color(_search_keyboard,lv_color_hex(0x00FFFF),LV_PART_ITEMS);lv_obj_set_style_text_font(_search_keyboard,&lv_font_montserrat_22,LV_PART_ITEMS);
    lv_obj_add_event_cb(_search_keyboard,keyboard_done_event,LV_EVENT_READY,this);lv_obj_add_event_cb(_search_keyboard,keyboard_done_event,LV_EVENT_CANCEL,this);
    lv_obj_add_flag(_search_keyboard,LV_OBJ_FLAG_HIDDEN);
}
void RadioBrowser::open_search(){
    if(!_owns_radio||_exit_requested||_search_pending)return;
    show_view(View::Search);
    const auto& q=_saved_filter;
    lv_dropdown_set_selected(_search_country_choice,0);lv_dropdown_set_selected(_search_tag_choice,0);
    lv_textarea_set_text(_search_name,q.name.c_str());lv_textarea_set_text(_search_tag,q.tag.c_str());
    lv_textarea_set_text(_search_country,q.country.c_str());lv_textarea_set_text(_search_language,q.language.c_str());
    for(unsigned j=0;j<sizeof(codecs)/sizeof(codecs[0]);++j)if(q.codec==codecs[j])lv_dropdown_set_selected(_search_codec,j);
    for(unsigned j=0;j<sizeof(rates)/sizeof(rates[0]);++j){if(q.min_bitrate==rates[j])lv_dropdown_set_selected(_search_min,j);if(q.max_bitrate==rates[j])lv_dropdown_set_selected(_search_max,j);}
    lv_dropdown_set_selected(_search_sort,q.sort);
    if(q.hide_broken)lv_obj_add_state(_search_hide,LV_STATE_CHECKED);else lv_obj_remove_state(_search_hide,LV_STATE_CHECKED);
    refresh_filter_info();
}
void RadioBrowser::hide_keyboard(){if(_search_keyboard){lv_keyboard_set_textarea(_search_keyboard,nullptr);lv_obj_add_flag(_search_keyboard,LV_OBJ_FLAG_HIDDEN);}}
void RadioBrowser::text_input_event(lv_event_t* e){
    auto* s=static_cast<RadioBrowser*>(lv_event_get_user_data(e));if(!s||!s->_owns_radio||s->_exit_requested||s->_view!=View::Search||s->_search_pending)return;
    s->create_keyboard();
    lv_keyboard_set_textarea(s->_search_keyboard,static_cast<lv_obj_t*>(lv_event_get_current_target(e)));
    lv_obj_clear_flag(s->_search_keyboard,LV_OBJ_FLAG_HIDDEN);
}
void RadioBrowser::keyboard_done_event(lv_event_t* e){auto* s=static_cast<RadioBrowser*>(lv_event_get_user_data(e));if(s)s->hide_keyboard();}
void RadioBrowser::reset_filters(){
    if(_search_pending)return;
    hide_keyboard();lv_textarea_set_text(_search_name,"");lv_textarea_set_text(_search_tag,"");lv_textarea_set_text(_search_country,"");lv_textarea_set_text(_search_language,"");
    for(auto* dd:{_search_country_choice,_search_tag_choice,_search_codec,_search_sort,_search_min,_search_max})lv_dropdown_set_selected(dd,0);
    lv_obj_add_state(_search_hide,LV_STATE_CHECKED);refresh_filter_info();
}
void RadioBrowser::refresh_filter_info(){
    if(!_search_status||!_search_name||_search_pending)return;
    browser_api::Query q;
    if(!read_filter(q)){set_text(_search_status,"Niepoprawne kryteria: sprawdz kraj ISO, dlugosc pol i zakres bitrate.");return;}
    set_text(_search_status,rb_search::summary(q));
}
void RadioBrowser::filter_changed_event(lv_event_t* e){auto* s=static_cast<RadioBrowser*>(lv_event_get_user_data(e));if(s&&s->_owns_radio&&!s->_exit_requested)s->refresh_filter_info();}
void RadioBrowser::apply_preset(unsigned n){
    if(_search_pending||n>=sizeof(rb_search::presets)/sizeof(rb_search::presets[0]))return;
    reset_filters();const auto q=rb_search::preset(n);
    lv_textarea_set_text(_search_tag,q.tag.c_str());lv_textarea_set_text(_search_country,q.country.c_str());
    for(unsigned i=0;i<sizeof(tags)/sizeof(tags[0]);++i)if(q.tag==tags[i])lv_dropdown_set_selected(_search_tag_choice,i);
    for(unsigned i=0;i<sizeof(countries)/sizeof(countries[0]);++i)if(q.country==countries[i])lv_dropdown_set_selected(_search_country_choice,i);
    for(unsigned i=0;i<sizeof(codecs)/sizeof(codecs[0]);++i)if(q.codec==codecs[i])lv_dropdown_set_selected(_search_codec,i);
    for(unsigned i=0;i<sizeof(rates)/sizeof(rates[0]);++i)if(q.min_bitrate==rates[i])lv_dropdown_set_selected(_search_min,i);
    lv_dropdown_set_selected(_search_sort,q.sort);refresh_filter_info();
}
void RadioBrowser::genre_quick_event(lv_event_t* e){auto* s=static_cast<RadioBrowser*>(lv_event_get_user_data(e));if(s&&s->_owns_radio&&!s->_exit_requested)s->apply_preset(5+lv_obj_get_index(static_cast<lv_obj_t*>(lv_event_get_current_target(e))));}
void RadioBrowser::preset_event(lv_event_t* e){auto* s=static_cast<RadioBrowser*>(lv_event_get_user_data(e));if(s&&s->_owns_radio&&!s->_exit_requested)s->apply_preset(lv_obj_get_index(static_cast<lv_obj_t*>(lv_event_get_current_target(e))));}
void RadioBrowser::country_preset_event(lv_event_t* e){auto* s=static_cast<RadioBrowser*>(lv_event_get_user_data(e));if(!s||!s->_owns_radio||s->_exit_requested||s->_search_pending)return;s->hide_keyboard();const auto n=lv_dropdown_get_selected(s->_search_country_choice);if(n<sizeof(countries)/sizeof(countries[0]))lv_textarea_set_text(s->_search_country,countries[n]);s->refresh_filter_info();}
void RadioBrowser::tag_preset_event(lv_event_t* e){auto* s=static_cast<RadioBrowser*>(lv_event_get_user_data(e));if(!s||!s->_owns_radio||s->_exit_requested||s->_search_pending)return;s->hide_keyboard();const auto n=lv_dropdown_get_selected(s->_search_tag_choice);if(n<sizeof(tags)/sizeof(tags[0]))lv_textarea_set_text(s->_search_tag,tags[n]);s->refresh_filter_info();}
bool RadioBrowser::read_filter(browser_api::Query& q){
    if(!_search_name)return false;
        q={};q.name=browser_api::trim(lv_textarea_get_text(_search_name));q.tag=browser_api::trim(lv_textarea_get_text(_search_tag));
        q.country=browser_api::upper(browser_api::trim(lv_textarea_get_text(_search_country)));q.language=browser_api::trim(lv_textarea_get_text(_search_language));
        const auto ci=lv_dropdown_get_selected(_search_codec),lo=lv_dropdown_get_selected(_search_min),hi=lv_dropdown_get_selected(_search_max);
        if(ci>=sizeof(codecs)/sizeof(codecs[0])||lo>=sizeof(rates)/sizeof(rates[0])||hi>=sizeof(rates)/sizeof(rates[0]))return false;
        q.codec=codecs[ci];q.min_bitrate=rates[lo];q.max_bitrate=rates[hi];q.sort=lv_dropdown_get_selected(_search_sort);q.hide_broken=lv_obj_has_state(_search_hide,LV_STATE_CHECKED);
    return browser_api::valid(q);
}
void RadioBrowser::confirm_search(){
    if(_search_pending)return;
    browser_api::Query q;
    if(!read_filter(q)){set_text(_search_status,"Sprawdz kraj ISO i zakres bitrate.");return;}
    _saved_filter=std::move(q);submit_search(0,true);
}
void RadioBrowser::submit_search(unsigned page,bool new_query){
    if(!_owns_radio||_exit_requested)return;
    hide_keyboard();
    if(_search_pending){set_text(_search_status,"Wyszukiwanie w toku...");favorite_notice("Wyszukiwanie w toku...","API");return;}
    if(_pending){set_text(_search_status,"Silnik zmienia stacje. Ponow za chwile.");favorite_notice("Silnik zajety","API");return;}
    browser_api::Query q=_last_query;
    if(new_query)q=_saved_filter;
    q.page=page;
    if(new_query)q.offset=0;
    else if(page<_page_offsets.size())q.offset=_page_offsets[page];
    else{favorite_notice("Brak kursora strony - wykonaj nowe wyszukiwanie","API");return;}
    if(!browser_api::valid(q)){set_text(_search_status,"Sprawdz kraj (2 litery ISO), zakres bitrate i dlugosc pol.");favorite_notice("Niepoprawne filtry","API");return;}
    if(!new_query){
        browser_api::Result cached;
        if(_page_history.load(q,cached)){
            _search_started=lv_tick_get();
            ESP_LOGI("RADIO_BROWSER","[PAGE CACHE] HIT page=%u pages=%u bytes=%u",page+1,(unsigned)_page_history.count(),(unsigned)_page_history.bytes());
            install_page(cached,true);return;
        }
        ESP_LOGI("RADIO_BROWSER","[PAGE CACHE] MISS page=%u",page+1);
    }
    _new_query=new_query;_quiet_since=0;_recovery_attempted=false;_recovery_resume=false;_recovery_resume_at=0;
    _click_uuid.clear();
    // Search has priority over best-effort click reporting. Do not start a
    // second worker until the cancelled one has completed its cleanup.
    if(browser_api::busy())browser_api::cancel();
    browser_artwork::pause_for_catalog(); // preserve completed cover and cancel only pending work
    _queued_query=std::move(q);_search_pending=true;_search_launch_pending=true;
    _search_cancelled=false;_search_prepared=false;_search_started=lv_tick_get();
    set_text(_search_status,"Wyszukiwanie HTTPS...\nZwalnianie zasobow poprzedniej strony.\nPOWROT anuluje wyszukiwanie.");
    favorite_notice("Wyszukiwanie strony "+std::to_string(page+1),"API");
}
void RadioBrowser::release_page_rows(){
    if(_view==View::Favorites)return; // same pool currently shows favorites
    _station_rows_updating=true;
    for(auto* row:_station_rows){if(!row)continue;
        lv_obj_add_flag(row,LV_OBJ_FLAG_HIDDEN);
        lv_label_set_long_mode(lv_obj_get_child(row,1),LV_LABEL_LONG_CLIP);
        for(int j=0;j<3;++j)lv_label_set_text_static(lv_obj_get_child(row,j),"");
    }
    if(_station_extent){lv_obj_set_size(_station_extent,1,1);lv_obj_scroll_to_y(_station_list,0,LV_ANIM_OFF);}
    _station_first_row=0;_station_rows_updating=false;
    _highlight=0;_number_len=0;_number[0]=0;
}
void RadioBrowser::restore_page(){
    if(_search_prepared)_page_backup.restore(_stations);
    _page_backup.clear();_search_prepared=false;
    refresh_indicators();refresh_caption();
    if(_view==View::Stations)show_view(View::Stations);
    rb_mem("page rollback");
}
// Only one audio-stop recovery per user request. Never bypass Guard.
bool RadioBrowser::recover_search(const char* reason){
    if(_recovery_attempted||_search_cancelled||_exit_requested||!_owns_radio||_paused||!radio_engine::running()||!active_station()||browser_api::busy()||browser_artwork::busy())return false;
    _recovery_attempted=true;_recovery_resume=true;
    ESP_LOGW("RADIO_BROWSER","[RECOVERY] STOP audio: %s",reason);
    rb_mem("recovery before stop");
    browser_artwork::pause_for_catalog();reset_meter();stop_engine_logged();
    _search_launch_pending=true;_search_started=lv_tick_get();_quiet_since=0;
    set_text(_search_status,"Odzyskiwanie DMA: chwilowa przerwa audio...");
    favorite_notice("Odzyskiwanie DMA - radio wznowi automatycznie","API");
    return true;
}
void RadioBrowser::resume_recovered_audio(){
    if(!_recovery_resume)return;
    _recovery_resume=false;
    if(!_owns_radio||_exit_requested||_paused||!active_station())return;
    // Existing pending-start path preserves the current station and view.
    _pending=true;_had_pcm=false;_fallback_attempted=false;
    _recovery_resume_at=lv_tick_get();
    set_text(_status_label,"Wznawianie radia po wyszukiwaniu...");
    ESP_LOGI("RADIO_BROWSER","[RECOVERY] resume queued");
}
void RadioBrowser::receive_search(){
    if(!_search_pending)return;
    auto finish=[&](const std::string& error){
        ++_api_fail;_api_note=error;_api_ms=lv_tick_get()-_search_started;
        _search_pending=false;_search_launch_pending=false;_search_cancelled=false;
        restore_page();
        set_text(_search_status,error+"\nPoprzednia strona zachowana. Mozesz ponowic.");favorite_notice(error,"API");
        _mem_check_pending=true;_mem_check_started=lv_tick_get();
        resume_recovered_audio();
    };
    if(_search_cancelled){if(!browser_api::busy()){browser_api::clear();finish("Anulowano");}return;}
    if(_search_launch_pending){
        if(_recovery_attempted&&radio_engine::running()){
            if(lv_tick_get()-_search_started>=5000U)finish("API: silnik nie zakonczyl pracy");
            return;
        }
        if(browser_api::busy()||browser_artwork::busy()){
            _quiet_since=0;
            if(lv_tick_get()-_search_started>5000U){_search_cancelled=true;browser_api::cancel();}
            return;
        }
        // Busy flags precede self-deletion. Allow idle reclamation and sample
        // the heap over multiple GUI timer cycles, without blocking LVGL.
        const uint32_t now=lv_tick_get();
        const size_t ram=heap_caps_get_free_size(MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT);
        const size_t dma=heap_caps_get_free_size(MALLOC_CAP_INTERNAL|MALLOC_CAP_DMA);
        const size_t largest=heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL|MALLOC_CAP_DMA);
        const auto drift=[](size_t a,size_t b){return a>b?a-b:b-a;};
        if(!_quiet_since||drift(ram,_quiet_ram)>512U||drift(dma,_quiet_dma)>512U||largest!=_quiet_largest){
            _quiet_since=now;_quiet_ram=ram;_quiet_dma=dma;_quiet_largest=largest;
        }
        if(now-_quiet_since<500U){
            if(now-_search_started>=5000U){if(!recover_search("niestabilna pamiec"))finish("API: pamiec niestabilna - ponow");}
            return;
        }
        if(!_search_prepared){
            rb_heap::log("RADIO_BROWSER","aux idle before page release");
            rb_mem("before page release");
            if(!_page_backup.save(_stations)){finish("Brak PSRAM na kopie strony");return;}
            ESP_LOGI("RADIO_BROWSER","[PAGE RELEASE] rows=%u backup=%u B",(unsigned)_stations.size(),(unsigned)_page_backup.bytes());
            // _playing is a separate copy, so audio does not depend on _stations.
            std::vector<browser_api::Station>().swap(_stations);
            release_page_rows();_search_prepared=true;
            if(_view==View::Stations)set_text(_list_title,"API | SZUKAM STR. "+std::to_string(_queued_query.page+1));
            refresh_indicators();refresh_caption();rb_mem("after page release");
            _quiet_since=0;
            // Give the idle task and LVGL a timer cycle to reclaim allocations.
            return;
        }
        if(const char* why=browser_api::launch_block_reason()){
            if(now-_search_started<5000U){
                set_text(_search_status,"Oczekiwanie na rezerwe RAM/DMA...");
                return;
            }
            const auto detail=browser_api::launch_block_detail();
            const std::string reason=detail.empty()?why:detail;
            ESP_LOGW("RADIO_BROWSER","[RESOURCE WAIT] timeout: %s",reason.c_str());
            rb_heap::log("RADIO_BROWSER","preflight timeout");
            if(recover_search(reason.c_str()))return;
            finish(std::string("API: ")+reason);return;
        }
        // Old search generations are no longer useful once a new search is
        // admitted. Keep only the independent rollback snapshot and offsets.
        // Do not discard cached pages for pagination or a preflight refusal.
        if(_new_query&&_page_history.count()){
            const unsigned pages=(unsigned)_page_history.count();
            const unsigned bytes=(unsigned)_page_history.bytes();
            rb_mem("before old search cache release");
            _page_history.clear();
            ESP_LOGI("RADIO_BROWSER","[PAGE CACHE] CLEAR old search pages=%u bytes=%u",pages,bytes);
            rb_mem("after old search cache release");
        }
        if(_recovery_attempted)rb_mem("recovery guard passed");
        rb_heap::log("RADIO_BROWSER","before API launch");
        _search_launch_pending=false;
        if(!browser_api::search(_queued_query)){
            const auto detail=browser_api::launch_block_detail();
            if(recover_search(detail.empty()?"task launch":detail.c_str()))return;
            finish(detail.empty()?"API: nie uruchomiono zadania":std::string("API: ")+detail);return;
        }
        return;
    }
    browser_api::Result r;
    if(!browser_api::poll(r))return;
    _api_stack=r.stack_free;
    if(!r.error.empty()){
        if(r.error.compare(0,6,"GUARD:")==0&&recover_search(r.error.c_str()))return;
        finish("API: "+r.error);return;
    }
    if(r.warning.find("GUARD:")!=std::string::npos&&recover_search(r.warning.c_str()))return;
    install_page(r,false);
    resume_recovered_audio();
}
void RadioBrowser::install_page(browser_api::Result& r,bool cached){
    if(!cached)++_api_ok;
    _api_raw=r.raw_count;_api_skipped=r.skipped;_api_ms=lv_tick_get()-_search_started;_api_note=cached?"CACHE PSRAM":r.warning.empty()?"OK":r.warning;
    _search_pending=false;_search_prepared=false;_page_backup.clear();
    if(!cached){
        if(_new_query)_page_history.clear();
        else _page_history.invalidate_from(r.query.page);
        _page_offsets.resize(r.query.page+1);
        _page_offsets[r.query.page]=browser_api::raw_offset(r.query);
        if(r.has_next)_page_offsets.push_back(r.next_offset);
        const bool saved=_page_history.save(r.query,r.stations,r.next_offset,r.raw_count,r.skipped,r.has_next,!r.warning.empty());
        ESP_LOGI("RADIO_BROWSER","[PAGE CACHE] %s page=%u pages=%u bytes=%u",saved?"STORE":"SKIP",r.query.page+1,(unsigned)_page_history.count(),(unsigned)_page_history.bytes());
    }
    _last_query=std::move(r.query);_has_next=r.has_next;_stations=std::move(r.stations);
    ESP_LOGI("RADIO_BROWSER","[PAGE] page=%u offset=%u next=%u accepted=%u",_last_query.page+1,browser_api::raw_offset(_last_query),r.next_offset,(unsigned)count());
    const auto n=result_index();_station=n<count()?n:0;
    refresh_indicators();refresh_caption();
    const auto note=std::string(cached?"Cache PSRAM: ":"Wyniki: ")+std::to_string(count())+" / "+std::to_string(r.raw_count)+" | pominieto "+std::to_string(r.skipped);
    set_text(_search_status,note+(r.warning.empty()?"":"\n"+r.warning)+"\n"+(_has_next?"Dostepna kolejna strona.":"Koniec wynikow tej odpowiedzi.")+(count()?"":"\nSprobuj zmienic filtry."));favorite_notice(note+(r.warning.empty()?"":" | czesciowe"),"API");
    if(_view==View::Search||_view==View::Stations)show_view(View::Stations);
    rb_mem(cached?"cached page installed":"new page installed");
    if(!cached){_mem_check_pending=true;_mem_check_started=lv_tick_get();}
}
void RadioBrowser::cancel_search(){if(_search_pending){_search_cancelled=true;_search_launch_pending=false;browser_api::clear();set_text(_search_status,"Anulowanie i zwalnianie zasobow...");favorite_notice("Anulowanie wyszukiwania","API");}hide_keyboard();}
void RadioBrowser::search_event(lv_event_t* e){auto*s=static_cast<RadioBrowser*>(lv_event_get_user_data(e));if(s&&s->_owns_radio&&!s->_exit_requested)s->confirm_search();}
void RadioBrowser::reset_event(lv_event_t* e){auto*s=static_cast<RadioBrowser*>(lv_event_get_user_data(e));if(s&&s->_owns_radio&&!s->_exit_requested){s->cancel_search();s->reset_filters();}}
void RadioBrowser::search_back_event(lv_event_t* e){auto*s=static_cast<RadioBrowser*>(lv_event_get_user_data(e));if(s&&s->_owns_radio&&!s->_exit_requested){s->cancel_search();s->show_view(View::Info);}}
void RadioBrowser::previous_page_event(lv_event_t* e){auto*s=static_cast<RadioBrowser*>(lv_event_get_user_data(e));if(s&&!s->_exit_requested&&s->_last_query.page)s->submit_search(s->_last_query.page-1,false);}
void RadioBrowser::next_page_event(lv_event_t* e){auto*s=static_cast<RadioBrowser*>(lv_event_get_user_data(e));if(s&&!s->_exit_requested&&s->_has_next)s->submit_search(s->_last_query.page+1,false);}

void RadioBrowser::render_rows()
{
    const int64_t began=esp_timer_get_time();
    _station_rows_updating=true;
    bool created=false;
    if(!_station_extent){
        created=true;
        _station_extent=lv_obj_create(_station_list);
        lv_obj_set_pos(_station_extent,0,0);
        lv_obj_set_style_bg_opa(_station_extent,LV_OPA_TRANSP,0);
        lv_obj_set_style_border_width(_station_extent,0,0);
        lv_obj_set_style_pad_all(_station_extent,0,0);
        lv_obj_clear_flag(_station_extent,LV_OBJ_FLAG_SCROLLABLE|LV_OBJ_FLAG_CLICKABLE);
        for(size_t j=0;j<STATION_ROW_POOL;++j){
            auto* row=lv_button_create(_station_list);_station_rows[j]=row;
            lv_obj_set_size(row,lv_pct(100),38);
            lv_obj_set_style_radius(row,5,0);
            lv_obj_set_style_bg_color(row,lv_color_hex(0x183A58),0);
            lv_obj_set_style_pad_all(row,5,0);
            lv_obj_add_event_cb(row,station_row_event,LV_EVENT_CLICKED,this);
            lv_obj_clear_flag(row,LV_OBJ_FLAG_SCROLLABLE);
            auto* num=lv_label_create(row);
            lv_obj_set_style_text_font(num,&lv_font_montserrat_16,0);
            lv_obj_set_style_text_color(num,lv_color_hex(0x00FFFF),0);
            lv_obj_align(num,LV_ALIGN_LEFT_MID,0,0);
            auto* lab=lv_label_create(row);
            lv_obj_set_width(lab,lv_pct(69));
            lv_obj_set_style_pad_left(lab,46,0);
            lv_obj_set_style_text_font(lab,&lv_font_montserrat_16,0);
            lv_obj_set_style_text_color(lab,lv_color_hex(0xFFFFFF),0);
            // Avoid 99 simultaneous marquee animations. Selected row only.
            lv_label_set_long_mode(lab,LV_LABEL_LONG_CLIP);
            lv_obj_align(lab,LV_ALIGN_LEFT_MID,0,0);
            auto* meta=lv_label_create(row);lv_obj_set_width(meta,lv_pct(30));
            lv_obj_set_style_text_font(meta,&lv_font_montserrat_16,0);lv_obj_set_style_text_color(meta,lv_color_hex(0xB0C4DE),0);
            lv_obj_set_style_text_align(meta,LV_TEXT_ALIGN_RIGHT,0);lv_label_set_long_mode(meta,LV_LABEL_LONG_CLIP);lv_obj_align(meta,LV_ALIGN_RIGHT_MID,0,0);
            lv_obj_add_flag(row,LV_OBJ_FLAG_HIDDEN);
        }
    }
    for(auto* row:_station_rows)lv_obj_add_flag(row,LV_OBJ_FLAG_HIDDEN);
    const int32_t extent=list_count()?static_cast<int32_t>(list_count()*40-2):1;
    lv_obj_set_size(_station_extent,1,extent);
    lv_obj_update_layout(_station_list);
    lv_obj_scroll_to_y(_station_list,0,LV_ANIM_OFF);
    _station_rows_updating=false;
    update_station_rows(true);
    ESP_LOGI("RADIO_BROWSER","[UI LIST] stations=%u pool=%u created=%d elapsed=%lld us",
        (unsigned)list_count(),(unsigned)STATION_ROW_POOL,int(created),(long long)(esp_timer_get_time()-began));
}
void RadioBrowser::update_station_rows(bool force)
{
    if(!_station_extent||_station_rows_updating)return;
    const int32_t scroll=lv_obj_get_scroll_y(_station_list);
    size_t first=scroll>0?static_cast<size_t>(scroll/40):0U;
    if(first) --first; // one overscan row before visible area
    if(list_count()&&first>=list_count())first=list_count()-1;
    if(!force&&first==_station_first_row)return;
    _station_rows_updating=true;
    _station_first_row=first;
    for(size_t j=0;j<STATION_ROW_POOL;++j){
        auto* row=_station_rows[j];
        const size_t idx=first+j;
        if(idx>=list_count()){lv_obj_add_flag(row,LV_OBJ_FLAG_HIDDEN);lv_label_set_long_mode(lv_obj_get_child(row,1),LV_LABEL_LONG_CLIP);for(int k=0;k<3;++k)lv_label_set_text_static(lv_obj_get_child(row,k),"");continue;}
        lv_obj_set_pos(row,0,static_cast<int32_t>(idx*40));
        auto* num=lv_obj_get_child(row,0);
        auto* lab=lv_obj_get_child(row,1);
        lv_label_set_text_fmt(num,"%03u",static_cast<unsigned>(idx+1));
        lv_label_set_long_mode(lab,idx==_highlight?LV_LABEL_LONG_SCROLL_CIRCULAR:LV_LABEL_LONG_CLIP);
        const auto& item=(_view==View::Favorites?_favorites:_stations)[idx];
        set_text(lab,radio_parse::station_name(item.name));
        auto codec=item.codec; if(codec=="OGG VORBIS")codec="VORBIS";else if(codec=="OGG OPUS")codec="OPUS";else if(codec=="OGG FLAC")codec="FLAC";
        set_text(lv_obj_get_child(row,2),(item.country.empty()?"--":item.country)+" "+codec+" "+(item.bitrate?std::to_string(item.bitrate)+"k":"--"));
        lv_obj_set_style_bg_color(row,lv_color_hex(idx==_highlight?0x087FAF:0x183A58),0);
        lv_obj_clear_flag(row,LV_OBJ_FLAG_HIDDEN);
    }
    _station_rows_updating=false;
}
void RadioBrowser::station_scroll_event(lv_event_t* e)
{
    auto* s=static_cast<RadioBrowser*>(lv_event_get_user_data(e));
    if(s&&!s->_exit_requested&&(s->_view==View::Stations||s->_view==View::Favorites))s->update_station_rows();
}
void RadioBrowser::highlight(size_t i)
{
    if(!list_count()){set_text(_input_label,"-");return;}
    _highlight=std::min(i,list_count()-1);
    if((_view==View::Stations||_view==View::Favorites)&&_station_extent){
        const int32_t top=static_cast<int32_t>(_highlight*40);
        const int32_t scroll=lv_obj_get_scroll_y(_station_list);
        const int32_t height=lv_obj_get_height(_station_list)-6;
        if(height>0){
            if(top<scroll)lv_obj_scroll_to_y(_station_list,top,LV_ANIM_OFF);
            else if(top+38>scroll+height)lv_obj_scroll_to_y(_station_list,top+38-height,LV_ANIM_OFF);
        }
        update_station_rows(true);
    }
    set_text(_input_label,std::to_string(_highlight+1));
}
void RadioBrowser::start_station(size_t n){if(n>=count())return;if(_search_pending){favorite_notice("Poczekaj lub anuluj wyszukiwanie");return;}_active_favorite=false;_station=n;start_selected(_stations[n]);}
void RadioBrowser::start_favorite(size_t n){if(n>=_favorites.size())return;if(_search_pending){favorite_notice("Poczekaj lub anuluj wyszukiwanie");return;}_active_favorite=true;start_selected(_favorites[n]);}
void RadioBrowser::start_selected(const browser_api::Station& station){
    if(_search_pending){favorite_notice("Poczekaj lub anuluj wyszukiwanie");return;}
    reset_meter();_play_started=_first_pcm_ms=0;_playing=station;_fallback_attempted=false;_had_pcm=false;_click_uuid.clear();if(browser_api::busy())browser_api::cancel();
    browser_artwork::stop();refresh_artwork();_pending=true;_paused=false;stop_engine_logged();
    set_text(_station_label,radio_parse::station_name(_playing.name));set_text(_artist,"-");set_text(_track,"-");set_text(_audio_info,"-- kb/s | -- Hz | -- bit");set_text(_status_label,"Laczenie...");set_diag_url("URL: "+_playing.url);set_text(_diag_buffer,"BUF: --");set_text(_diag_errors,"HTTP -- | R:0 | P:0");update_buffer_line(_diag_session,radio_engine::Info{});update_artwork_line(_diag_times,"--:--:--");refresh_indicators();set_text(_play_label,LV_SYMBOL_PAUSE);show_view(View::Info);
}
void RadioBrowser::next(int step){
    if(_view==View::Favorites||((_view==View::Info||_view==View::Diagnostics)&&_active_favorite)){const size_t n=_favorites.size();if(!n)return;const auto i=favorite_index();start_favorite(i<n?(i+n+step)%n:(step<0?n-1:0));}
    else if(count()){const auto i=result_index();start_station(i<count()?(i+count()+step)%count():(step<0?count()-1:0));}
}
void RadioBrowser::commit(){
    if(_view==View::Search){confirm_search();return;}
    if(_search_pending){favorite_notice("Poczekaj lub anuluj wyszukiwanie");return;}
    if(_view==View::Info||_view==View::Diagnostics){if(active_station())start_selected(_playing);return;}
    const auto n=_number_len?static_cast<size_t>(atoi(_number)):_highlight+1;
    if(!n||n>list_count())return;
    if(_view==View::Favorites)start_favorite(n-1);else start_station(n-1);
}
void RadioBrowser::append_digit(char d){if(_view==View::Search)return;if(_view==View::Info||_view==View::Diagnostics)show_view(_active_favorite?View::Favorites:View::Stations);if(_number_len>=2)_number_len=0;_number[_number_len++]=d;_number[_number_len]=0;unsigned n=atoi(_number);if(n&&n<=list_count())highlight(n-1);set_text(_input_label,_number);}
void RadioBrowser::view_event(lv_event_t*e){auto*s=static_cast<RadioBrowser*>(lv_event_get_user_data(e));if(s&&s->_owns_radio&&!s->_exit_requested)s->show_view(s->_view==View::Stations?View::Info:View::Stations);}
void RadioBrowser::bank_plus_event(lv_event_t*e){auto*s=static_cast<RadioBrowser*>(lv_event_get_user_data(e));if(s&&s->_owns_radio&&!s->_exit_requested){if(s->_search_pending){s->favorite_notice("Wyszukiwanie w toku...","API");return;}s->open_search();}}
void RadioBrowser::station_row_event(lv_event_t*e){
    auto*s=static_cast<RadioBrowser*>(lv_event_get_user_data(e));
    if(!s||!s->_owns_radio||s->_exit_requested||s->_station_rows_updating)return;
    auto* r=static_cast<lv_obj_t*>(lv_event_get_current_target(e));
    for(size_t j=0;j<STATION_ROW_POOL;++j){
        if(s->_station_rows[j]!=r)continue;
        const size_t idx=s->_station_first_row+j;
        if(idx>=s->list_count())return;
        s->_number_len=0;s->_number[0]=0;
        lv_obj_set_style_text_color(s->_input_label,lv_color_hex(0x00FFFF),0);
        s->highlight(idx);return;
    }
}
void RadioBrowser::keypad_event(lv_event_t*e){auto*s=static_cast<RadioBrowser*>(lv_event_get_user_data(e));if(!s||!s->_owns_radio||s->_exit_requested)return;auto *m=static_cast<lv_obj_t*>(lv_event_get_target(e));auto*t=lv_buttonmatrix_get_button_text(m,lv_buttonmatrix_get_selected_button(m));if(!t)return;if(!strcmp(t,"OK")){s->commit();return;}if(s->_view==View::Search){if(!strcmp(t,"C")){s->cancel_search();s->show_view(View::Info);}return;}if(t[0]>='0'&&t[0]<='9'&&!t[1]){s->append_digit(t[0]);return;}s->_number_len=0;s->_number[0]=0;lv_obj_set_style_text_color(s->_input_label,lv_color_hex(0x00FFFF),0);if(!strcmp(t,"C")){s->cancel_search();s->show_view(View::Info);return;}if(!strcmp(t,LV_SYMBOL_LEFT)){s->next(-1);return;}if(!strcmp(t,LV_SYMBOL_RIGHT)){s->next(1);return;}bool up=!strcmp(t,LV_SYMBOL_UP),down=!strcmp(t,LV_SYMBOL_DOWN);if(!up&&!down)return;if(s->_view==View::Info||s->_view==View::Diagnostics){s->show_view(s->_active_favorite?View::Favorites:View::Stations);}auto n=s->list_count();if(n)s->highlight((s->_highlight+(up?n-1:1))%n);}
void RadioBrowser::volume_event(lv_event_t *e){auto*s=static_cast<RadioBrowser*>(lv_event_get_user_data(e));if(!s||!s->_owns_radio||s->_exit_requested)return;int v=lv_slider_get_value(s->_volume_slider);board_codec_volume_set(v,nullptr);lv_label_set_text_fmt(s->_volume_label,"GLOSNOSC %d%%",v);}
void RadioBrowser::mute_event(lv_event_t*e){auto*s=static_cast<RadioBrowser*>(lv_event_get_user_data(e));if(!s||!s->_owns_radio||s->_exit_requested)return;s->_muted=!s->_muted;radio_engine::mute(s->_muted);set_text(s->_mute_label,s->_muted?LV_SYMBOL_MUTE:LV_SYMBOL_VOLUME_MAX);lv_obj_set_style_text_color(s->_mute_label,lv_color_hex(s->_muted?0xFFA600:0x00FFFF),0);}
void RadioBrowser::playback_event(lv_event_t*e){auto*s=static_cast<RadioBrowser*>(lv_event_get_user_data(e));if(!s||!s->_owns_radio||s->_exit_requested||!s->active_station())return;if(s->_recovery_resume||s->_pending||radio_engine::running()){s->_recovery_resume=false;s->_recovery_resume_at=0;s->reset_meter();s->_pending=false;s->_paused=true;s->_click_uuid.clear();browser_artwork::stop();s->stop_engine_logged();set_text(s->_play_label,LV_SYMBOL_PLAY);}else s->start_selected(s->_playing);}
void RadioBrowser::exit_event(lv_event_t*e){auto*s=static_cast<RadioBrowser*>(lv_event_get_user_data(e));if(s)s->request_exit();}
void RadioBrowser::request_exit(){_recovery_resume=false;_recovery_resume_at=0;reset_meter();if(!_owns_radio){notifyCoreClosed();return;}cancel_search();browser_api::cancel();_click_uuid.clear();browser_artwork::stop();_exit_requested=true;_pending=false;stop_engine_logged();radio_services::stop();set_text(_status_label,"Zamykanie radia...");}
// Calendar pages are refreshed without interrupting the currently displayed item.
void RadioBrowser::update_calendar_pages(const radio_services::Data &data) {
    std::vector<std::string> pages;
    pages.push_back(display_text(data.calendar2));
    for (const auto &entry : data.calendar_details) {
        if (!entry.empty()) { pages.push_back(display_text(entry)); }
    }
    if (pages != _calendar_pages) { _calendar_pages = std::move(pages); }
}

void RadioBrowser::begin_calendar_page(uint32_t now) {
    if (_calendar_pages.empty()) { return; }
    _calendar_index %= _calendar_pages.size();
    lv_label_set_text(_calendar,_calendar_pages[_calendar_index].c_str());
    lv_obj_set_x(_calendar,0);
    lv_obj_update_layout(_calendar_view);
    _calendar_distance=std::max<int32_t>(0,lv_obj_get_width(_calendar)-lv_obj_get_content_width(_calendar_view));
    _calendar_started=now;
    _calendar_end_hold=false;
    _calendar_active=true;
}

void RadioBrowser::set_diag_url(const std::string& text) {
    if(!_diag_url || text==lv_label_get_text(_diag_url))return;
    lv_label_set_text(_diag_url,text.c_str());
    _url_visible=false;
    lv_obj_set_x(_diag_url,0);
}
void RadioBrowser::update_diag_url(uint32_t now) {
    if(!_url_view || !_diag_url)return;
    if(_view!=View::Diagnostics){_url_visible=false;return;}
    if(!_url_visible){
        lv_obj_set_x(_diag_url,0);
        lv_obj_update_layout(_url_view);
        _url_distance=std::max<int32_t>(0,lv_obj_get_width(_diag_url)-lv_obj_get_content_width(_url_view));
        _url_started=now;_url_end_hold=false;_url_visible=true;
    }
    if(!_url_distance)return;
    const uint32_t elapsed=now-_url_started;
    if(_url_end_hold){
        if(elapsed>=3000U){lv_obj_set_x(_diag_url,0);_url_started=now;_url_end_hold=false;}
        return;
    }
    if(elapsed<2000U)return;
    const uint64_t pixels=uint64_t(elapsed-2000U)*25U/1000U;
    const int32_t offset=static_cast<int32_t>(std::min<uint64_t>(pixels,static_cast<uint64_t>(_url_distance)));
    if(lv_obj_get_x(_diag_url)!=-offset)lv_obj_set_x(_diag_url,-offset);
    if(offset>=_url_distance){_url_end_hold=true;_url_started=now;}
}
// Exact normalized comparison only: do not reject genuine titles containing a station name.
static std::string station_key(const std::string& text){
    std::string result;
    for(unsigned char c:text){if(std::isalnum(c))result+=char(std::tolower(c));else if(c>=128)result+=char(c);}
    return result;
}
void RadioBrowser::calendar_timer_cb(lv_timer_t *timer) {
    auto *s=static_cast<RadioBrowser*>(lv_timer_get_user_data(timer));
    if (!s || !s->_owns_radio || s->_exit_requested || !s->_calendar_view) { return; }
    s->update_diag_url(lv_tick_get());
    if (s->_view != View::Info) {
        s->_calendar_visible=false;
        return;
    }
    if (s->_calendar_pages.empty()) { return; }
    const uint32_t now=lv_tick_get();
    if (!s->_calendar_visible || !s->_calendar_active) {
        s->_calendar_visible=true;
        s->begin_calendar_page(now);
        return;
    }
    if (s->_calendar_end_hold) {
        if (now-s->_calendar_started >= 3000U) {
            s->_calendar_index=(s->_calendar_index+1)%s->_calendar_pages.size();
            s->begin_calendar_page(now);
        }
        return;
    }
    // Start hold: 1 second. Move at 35 px/s; stop with the final glyph visible.
    const uint32_t elapsed=now-s->_calendar_started;
    if (elapsed < 1000U) { return; }
    const uint64_t pixels=static_cast<uint64_t>(elapsed-1000U)*35U/1000U;
    const int32_t offset=static_cast<int32_t>(std::min<uint64_t>(pixels,static_cast<uint64_t>(s->_calendar_distance)));
    lv_obj_set_x(s->_calendar,-offset);
    if (offset >= s->_calendar_distance) {
        s->_calendar_end_hold=true;
        s->_calendar_started=now;
    }
}

void RadioBrowser::status_timer_cb(lv_timer_t*t){
    auto*s=static_cast<RadioBrowser*>(lv_timer_get_user_data(t));if(!s||!s->_owns_radio)return;s->update_clock();
    if(s->_stop_mem_pending&&!radio_engine::running()){s->_stop_mem_pending=false;rb_mem("engine stopped (GUI observation)");}
    const bool artwork_busy=browser_artwork::busy();
    if(artwork_busy){s->_art_was_busy=true;s->_art_cleanup_pending=false;}
    else if(s->_art_was_busy){s->_art_was_busy=false;s->_art_cleanup_pending=true;s->_art_cleanup_at=lv_tick_get();}
    if(s->_art_cleanup_pending&&!artwork_busy&&!browser_api::busy()&&lv_tick_get()-s->_art_cleanup_at>=1000U){
        s->_art_cleanup_pending=false;rb_mem("Artwork idle cleanup (GUI observation)");
    }
    if(s->_exit_requested){
        if(!browser_api::busy()&&!browser_artwork::busy()&&!radio_engine::running()&&!radio_services::running()){
            std::unique_lock<std::mutex> gate(radio_tls_guard::auxiliary_mutex(),std::try_to_lock);
            if(gate.owns_lock()){gate.unlock();s->notifyCoreClosed();}
        }return;
    }
    // Timer context, not an LVGL button/keyboard event: safe to delete children.
    if(s->_view!=View::Diagnostics)s->release_diagnostics();
    if(s->_view!=View::Info)s->release_meter_canvas();
    if(s->_view!=View::Search)s->release_search_form();
    else if(s->_search_keyboard&&lv_obj_has_flag(s->_search_keyboard,LV_OBJ_FLAG_HIDDEN)){
        lv_obj_delete(s->_search_keyboard);s->_search_keyboard=nullptr;
        rb_mem("keyboard released");
    }
    s->update_ui_timeouts(lv_tick_get());s->receive_search();
    if(s->_mem_check_pending&&!browser_api::busy()&&lv_tick_get()-s->_mem_check_started>=1000U){s->_mem_check_pending=false;rb_mem("after API idle cleanup");rb_heap::log("RADIO_BROWSER","API idle cleanup observation");}
    int vol=std::max(0,std::min(100,board_codec_volume_get()));
    if(lv_slider_get_value(s->_volume_slider)!=vol){lv_slider_set_value(s->_volume_slider,vol,LV_ANIM_OFF);lv_label_set_text_fmt(s->_volume_label,"GLOSNOSC %d%%",vol);}
    if(s->_view==View::Info){
    auto data=radio_services::snapshot();
    if(s->_weather_icon_last!=data.weather_icon){s->_weather_icon_last=data.weather_icon;radio_weather_icon::draw(s->_weather_pixels,data.weather_icon);lv_obj_invalidate(s->_weather_canvas);}
    set_text(s->_weather,data.weather);set_text(s->_weather2,data.weather_details.empty()?"-":data.weather_details[(lv_tick_get()/10000)%data.weather_details.size()]);set_text(s->_date,data.date);s->update_calendar_pages(data);
    }
    if(s->_pending){
        if(s->_recovery_resume_at&&lv_tick_get()-s->_recovery_resume_at<500U)return;
        if(!browser_api::busy()&&!browser_artwork::busy()&&!radio_engine::running()&&!openfm_engine::is_running()&&!sd_engine::running()){
            const bool recovered=s->_recovery_resume_at!=0;
            s->_pending=false;s->_recovery_resume_at=0;const auto* active=s->active_station();if(!active)return;
            ESP_LOGI("RADIO_BROWSER","[SELECT] station=%u favorite=%d uuid=%s",(unsigned)(s->_station+1),int(s->_active_favorite),active->uuid.c_str());
            s->_play_started=lv_tick_get();s->_first_pcm_ms=0;
            const bool started=radio_engine::start_with_psram(active->url);
            if(recovered)ESP_LOGI("RADIO_BROWSER","[RECOVERY] resume start=%d",int(started));
            if(!started)set_text(s->_status_label,"Blad uruchomienia silnika");
            // CLICK disabled for FIX4 diagnostics.
        }return;
    }
    const auto* active=s->active_station();if(!active){s->refresh_diagnostics(radio_engine::Info{});return;}auto i=radio_engine::info();
    s->_meter_rate=!s->_paused&&i.pcm_output_ready&&radio_engine::running()?i.rate:0;
    rb_meter::set_rate(s->_meter_rate);
    if(i.pcm_output_ready&&!s->_had_pcm&&s->_play_started)s->_first_pcm_ms=lv_tick_get()-s->_play_started;
    if(i.pcm_output_ready||i.audio_seconds)s->_had_pcm=true;
    s->refresh_diagnostics(i);
    // One fallback only, before first audio. Never stop a working stream or
    // switch URLs during a search, a user pause, or a deliberate station change.
    if(!s->_paused&&!s->_search_pending&&!s->_had_pcm&&!s->_fallback_attempted&&
       !active->alternate_url.empty()&&active->alternate_url!=active->url&&
       (!i.last_error.empty()&&(i.reconnects||!radio_engine::running()))){
        s->_fallback_attempted=true;
        s->_playing.url.swap(s->_playing.alternate_url);
        s->_click_uuid.clear();if(browser_api::busy())browser_api::cancel();
        s->reset_meter();browser_artwork::stop();s->stop_engine_logged();s->_pending=true;
        set_text(s->_status_label,"Proba adresu alternatywnego...");
        ESP_LOGI("RADIO_BROWSER","[URL FALLBACK] uuid=%s",active->uuid.c_str());
        return;
    }
    if(!s->_paused && radio_engine::running() && i.rate && art_canvas && !s->_search_pending && s->_view!=View::Search && !browser_api::busy()){const auto key=station_key(i.artist+" "+i.title);
        const auto artist_key=station_key(i.artist), title_key=station_key(i.title);
        const auto icy_key=station_key(i.icy_name), name_key=station_key(active->name);
        const bool station_meta=(!key.empty()&&(key==icy_key||key==station_key(i.icy_description)||key==name_key))||
            (!icy_key.empty()&&(artist_key==icy_key||title_key==icy_key))||
            (!name_key.empty()&&(artist_key==name_key||title_key==name_key));
        if(station_meta)browser_artwork::request("","");
        else browser_artwork::request(i.artist,i.title);
        refresh_artwork();}
    if(s->_view==View::Diagnostics){
    // Preserve URL exactly as supplied by the engine (including query string).
    const std::string url="URL: "+(i.url.empty()?std::string("--"):i.url);
    s->set_diag_url(url);
    char buf[64];
    uint32_t color=0xB0C4DE;
    if(i.buffer_capacity){
        const unsigned percent=static_cast<unsigned>(uint64_t(i.buffer_bytes)*100/i.buffer_capacity);
        snprintf(buf,sizeof(buf),"BUF %u/%uK %u%%",(unsigned)(i.buffer_bytes/1024),(unsigned)(i.buffer_capacity/1024),percent);
        color=percent>=50?0x9CFF29:percent>=25?0xFFD700:percent>=10?0xFFA600:0xFF5050;
    }else snprintf(buf,sizeof(buf),"BUF: --");
    set_text(s->_diag_buffer,buf);
    lv_obj_set_style_text_color(s->_diag_buffer,lv_color_hex(color),0);
    const std::string diag="HTTP "+(i.http_status>0?std::to_string(i.http_status):std::string("--"))+
        " | R:"+std::to_string(i.reconnects)+" | P:"+std::to_string(i.buffer_empty_events)+
        " | PCM:"+std::to_string(i.pcm_gaps)+" | "+(i.last_error.empty()?std::string("Brak bledow"):i.last_error);
    set_text(s->_diag_errors,diag);
    // RX is a 3-second average of HTTP body bytes, not the codec bitrate.
    const auto duration=[](uint32_t seconds){
        char t[24];snprintf(t,sizeof(t),"%02u:%02u:%02u",(unsigned)(seconds/3600),(unsigned)(seconds/60%60),(unsigned)(seconds%60));return std::string(t);
    };
    update_buffer_line(s->_diag_session,i);
    update_artwork_line(s->_diag_times,duration(i.session_seconds));
    }
    set_text(s->_artist,i.artist.empty()?"-":i.artist);set_text(s->_track,i.title.empty()?"-":i.title);if(i.rate){char b[128];const std::string br=i.bitrate?std::to_string(i.bitrate/1000):"--";snprintf(b,sizeof(b),"%s kb/s | %u Hz | %u bit | %s",br.c_str(),(unsigned)i.rate,(unsigned)i.bits,i.format.c_str());set_text(s->_audio_info,b);}set_text(s->_status_label,s->_recovery_resume?"Odzyskiwanie DMA...":s->_paused?"Pauza":i.status);set_text(s->_play_label,(s->_recovery_resume||radio_engine::running())?LV_SYMBOL_PAUSE:LV_SYMBOL_PLAY);}
void RadioBrowser::diagnostics_event(lv_event_t* e){
    auto* s=static_cast<RadioBrowser*>(lv_event_get_user_data(e));
    if(s&&s->_owns_radio&&!s->_exit_requested)s->show_view(s->_view==View::Diagnostics?View::Info:View::Diagnostics);
}
void RadioBrowser::stop_engine_logged(){
    if(radio_engine::running()){rb_mem("before engine stop");_stop_mem_pending=true;}
    radio_engine::stop();
}
void RadioBrowser::reset_meter(){
    rb_meter::set_rate(0);_meter_rate=0;_meter_at=0;_meter_log_at=0;
    for(int c=0;c<2;++c){_meter_hold[c]=-40;_meter_until[c]=0;}
    for(int& n:_meter_prev)n=-1;
}
namespace {
constexpr int rb_meter_w=500,rb_meter_h=37;
uint16_t rb_rgb565(uint32_t c){return uint16_t(((c>>8)&0xf800)|((c>>5)&0x07e0)|((c>>3)&0x001f));}
}
void RadioBrowser::create_meter(){
    auto label=[&](int x,int y,const char* t,uint32_t color){auto* o=lv_label_create(_info_view);lv_obj_set_style_text_font(o,&lv_font_montserrat_16,0);lv_obj_set_style_text_color(o,lv_color_hex(color),0);lv_label_set_text(o,t);lv_obj_set_pos(o,x,y);return o;};
    // Identical 40-segment geometry and relative scale as OpenFM FIX4.
    label(0,429,"L",0x00FFFF);label(0,449,"R",0x00FFFF);
    for(int mark:{-40,-30,-20,-10,0,10}){char b[16];snprintf(b,sizeof(b),mark==10?"+%d dB":"%d",mark);int x=21+(mark+40)*480/50;label(mark==10?x-54:mark==-40?x:x-10,468,b,mark==10?0xFF5050:mark==0?0xFFD700:0xB0C4DE);}
    ensure_meter_canvas();
}
void RadioBrowser::ensure_meter_canvas(){
    if(_meter_canvas)return;
    _meter_pixels=static_cast<uint16_t*>(heap_caps_malloc(rb_meter_w*rb_meter_h*sizeof(uint16_t),MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT));
    if(!_meter_pixels){ESP_LOGW("RADIO_BROWSER","[LEVEL] meter canvas allocation failed");return;}
    std::fill_n(_meter_pixels,rb_meter_w*rb_meter_h,rb_rgb565(0x10243B));
    _meter_canvas=lv_canvas_create(_info_view);lv_canvas_set_buffer(_meter_canvas,_meter_pixels,rb_meter_w,rb_meter_h,LV_COLOR_FORMAT_RGB565);lv_obj_set_pos(_meter_canvas,21,430);lv_obj_clear_flag(_meter_canvas,LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(_meter_canvas,[](lv_event_t* e){free(lv_event_get_user_data(e));},LV_EVENT_DELETE,_meter_pixels);
    for(int& n:_meter_prev)n=-1;
}
void RadioBrowser::release_meter_canvas(){
    if(!_meter_canvas)return;
    lv_obj_delete(_meter_canvas);_meter_canvas=nullptr;_meter_pixels=nullptr;
    rb_mem("meter canvas released");
}
void RadioBrowser::meter_timer_cb(lv_timer_t* t){auto* s=static_cast<RadioBrowser*>(lv_timer_get_user_data(t));if(s&&s->_owns_radio&&!s->_exit_requested)s->update_meter();}
void RadioBrowser::update_meter(){
    const auto v=rb_meter::read(true);const int64_t now=esp_timer_get_time();
    const float dt=_meter_at?std::min(1.0f,float(now-_meter_at)/1000000.0f):0.05f;_meter_at=now;
    const bool live=!_paused&&!_pending&&v.frames;
    if(live&&v.frames==3*( _meter_rate/20U)&&(!_meter_log_at||now-_meter_log_at>=2000000)){
        _meter_log_at=now;
        auto dbfs=[](uint32_t a){return a?20.0*std::log10(double(a)/32768.0):-120.0;};
        const double l=dbfs(v.rms[0]),r=dbfs(v.rms[1]),pl=dbfs(v.window_peak[0]),pr=dbfs(v.window_peak[1]);
        ESP_LOGI("RADIO_BROWSER","[LEVEL] RMS150 dBFS L=%.2f R=%.2f | PEAK150 dBFS L=%.2f R=%.2f | CREST dB L=%.2f R=%.2f | frames=%u",l,r,pl,pr,v.rms[0]?pl-l:0.0,v.rms[1]?pr-r:0.0,unsigned(v.frames));
    }
    int level[2],hold[2];
    for(int c=0;c<2;++c){const float rms=rb_meter::db(live?v.rms[c]:0),peak=rb_meter::db(live?v.peak[c]:0);
        if(!live){_meter_hold[c]=-40;_meter_until[c]=0;}
        else if(peak>-40&&peak>=_meter_hold[c]){_meter_hold[c]=peak;_meter_until[c]=now+750000;}
        else if(now>=_meter_until[c])_meter_hold[c]=std::max(rms,_meter_hold[c]-24.0f*dt);
        level[c]=rb_meter::segments(rms);hold[c]=rb_meter::segments(_meter_hold[c])-1;
    }
    if(!_meter_canvas||!_meter_pixels||_view!=View::Info){for(int& n:_meter_prev)n=-1;return;}
    if(level[0]==_meter_prev[0]&&level[1]==_meter_prev[1]&&hold[0]==_meter_prev[2]&&hold[1]==_meter_prev[3])return;
    for(int c=0;c<2;++c)for(int j=0;j<40;++j){
        if(_meter_prev[c]>=0 && (j<level[c])==(j<_meter_prev[c]) && (j==hold[c])==(j==_meter_prev[c+2]))continue;
        const uint16_t col=rb_rgb565(j>=level[c]?0x253D52:j<24?0x00DF6D:j<32?0xFFD700:0xFF5050);const int x=j*12,y=c*20;
        for(int yy=y;yy<y+15;++yy)for(int xx=x;xx<x+10;++xx)_meter_pixels[yy*rb_meter_w+xx]=col;
        if(j==hold[c])for(int yy=y;yy<y+15;++yy)_meter_pixels[yy*rb_meter_w+x+8]=0xffff;
    }
    _meter_prev[0]=level[0];_meter_prev[1]=level[1];_meter_prev[2]=hold[0];_meter_prev[3]=hold[1];
    lv_obj_invalidate(_meter_canvas);
}
void RadioBrowser::refresh_diagnostics(const radio_engine::Info& i){
    const auto now=lv_tick_get();if(_diag_sample&&now-_diag_sample<1000U&&_view!=View::Diagnostics)return;
    _diag_sample=now;
    const auto ramcap=MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT,dmacap=MALLOC_CAP_INTERNAL|MALLOC_CAP_DMA;
    const uint32_t ram=heap_caps_get_free_size(ramcap),dma=heap_caps_get_free_size(dmacap),largest=heap_caps_get_largest_free_block(dmacap),psram=heap_caps_get_free_size(MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);
    _ram_min=std::min(_ram_min,ram);_dma_min=std::min(_dma_min,dma);_largest_min=std::min(_largest_min,largest);
    if(_view!=View::Diagnostics||!_diag_view)return;
    char b[256];auto line=[&](lv_obj_t* o,const char* fmt,auto... args){snprintf(b,sizeof(b),fmt,args...);set_text(o,b);};
    set_text(_diag_station,active_station()?_playing.name:"Brak wybranej stacji");set_text(_diag_state,"STATUS: "+(_paused?std::string("Pauza"):i.status));
    if(i.rate)line(_diag_audio,"%s | %u kb/s | %u Hz | %u bit",i.format.c_str(),unsigned(i.bitrate/1000),unsigned(i.rate),unsigned(i.bits));else set_text(_diag_audio,"-- kb/s | -- Hz | -- bit");
    if(i.pcm_output_ready)line(_diag_pcm,"PCM: %u/%u KiB | MIN/AVG: %u/%u ms",unsigned(i.pcm_buffer_bytes/1024),unsigned(i.pcm_buffer_capacity/1024),unsigned(i.pcm_buffer_min_ms),unsigned(i.pcm_buffer_avg_ms));else set_text(_diag_pcm,"PCM: -- | MIN/AVG: --");
    const auto v=rb_meter::read();if(v.frames){auto dbfs=[](uint32_t x){return x?20.0*std::log10(double(x)/32768.0):-120.0;};line(_diag_levels,"RMS150 dBFS L: %.1f | R: %.1f",dbfs(v.rms[0]),dbfs(v.rms[1]));}else set_text(_diag_levels,"RMS150 dBFS L: -- | R: --");
    line(_diag_api,"API: %s | OK: %u | ERR: %u | %.2f s",_search_pending?"SEARCH":browser_api::busy()?"BUSY":"IDLE",_api_ok,_api_fail,double(_api_ms)/1000);
    line(_diag_api_result,"STR. %u | %u/%u | SKIP: %u",_last_query.page+1,unsigned(count()),_api_raw,_api_skipped);
    line(_diag_ram,"RAM: %u KiB | PSRAM: %.2f MiB",unsigned(ram/1024),double(psram)/1048576);
    line(_diag_dma,"DMA: %u KiB | LARGEST: %u KiB",unsigned(dma/1024),unsigned(largest/1024));
    lv_obj_set_style_text_color(_diag_dma,lv_color_hex(dma>=64*1024&&largest>=40*1024?0x00FF7B:largest>=28*1024?0xFFA600:0xFF5050),0);
    line(_diag_min,"MIN RAM/DMA/BLOK (probki): %u/%u/%u KiB",unsigned(_ram_min/1024),unsigned(_dma_min/1024),unsigned(_largest_min/1024));
    line(_diag_uptime,"UPTIME: %u s | AUDIO: %u s",unsigned((now-_diag_open)/1000),unsigned(i.audio_seconds));
    set_text(_diag_meta,"ICY: "+(i.icy_name.empty()?std::string("--"):i.icy_name));
    if(_first_pcm_ms)line(_diag_start,"START PCM (obserwacja GUI): ~%u ms",unsigned(_first_pcm_ms));else set_text(_diag_start,"START PCM: --");
    if(_api_stack)line(_diag_stack,"STACK API: %u B wolne / 8192 B",_api_stack);else set_text(_diag_stack,"STACK API: --");
    set_text(_diag_api_note,"OSTATNIE API: "+(_api_note.empty()?std::string("--"):_api_note));
}
void RadioBrowser::update_clock()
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
    radio_clock::draw(_clock_pixels, text);
    lv_obj_invalidate(_clock_canvas);
}
bool RadioBrowser::back(){if(_search_pending&&_owns_radio&&!_exit_requested){cancel_search();show_view(View::Info);return true;}if(_view==View::Diagnostics&&_owns_radio&&!_exit_requested){show_view(View::Info);return true;}if(_view==View::Search&&_owns_radio&&!_exit_requested){cancel_search();show_view(View::Info);return true;}request_exit();return true;}
bool RadioBrowser::close(){_recovery_resume=false;_recovery_resume_at=0;reset_meter();if(_meter_timer){lv_timer_delete(_meter_timer);_meter_timer=nullptr;}_meter_canvas=nullptr;_meter_pixels=nullptr;_diag_view=nullptr;clear_diagnostic_handles();_diag_button=nullptr;if(_owns_radio){browser_api::clear();browser_artwork::stop();stop_engine_logged();radio_services::stop();}_owns_radio=false;_suspended=false;_search_pending=false;_search_launch_pending=false;_search_cancelled=false;_search_prepared=false;_mem_check_pending=false;_page_backup.clear();_page_history.clear();_quiet_since=0;_queued_query={};_last_query={};_saved_filter={};std::vector<unsigned>().swap(_page_offsets);_click_uuid.clear();art_canvas=nullptr;art_fallback=nullptr;_pending=false;if(_status_timer){lv_timer_delete(_status_timer);_status_timer=nullptr;}if(_calendar_timer){lv_timer_delete(_calendar_timer);_calendar_timer=nullptr;}_favorite_notice_active=false;_player_root=nullptr;_search_view=nullptr;_search_name=_search_tag=_search_country=_search_language=_search_codec=_search_min=_search_max=_search_sort=_search_hide=_search_keyboard=_search_status=_search_country_choice=_search_tag_choice=nullptr;for(auto& text:_filter_text)std::string().swap(text);_page_controls=nullptr;std::vector<browser_api::Station>().swap(_stations);std::vector<browser_api::Station>().swap(_favorites);_playing={};_favorite_controls=nullptr;_favorite_notice=nullptr;_favorite_view_label=nullptr;_favorite_add_label=nullptr;_station_extent=nullptr;for(auto& row:_station_rows)row=nullptr;_url_view=nullptr;_diag_url=nullptr;_diag_times=nullptr;_url_visible=false;_calendar_view=nullptr;_calendar=nullptr;std::vector<std::string>().swap(_calendar_pages);_clock_canvas=nullptr;_weather_canvas=nullptr;return true;}
ESP_UTILS_REGISTER_PLUGIN_WITH_CONSTRUCTOR(systems::base::App, RadioBrowser, "RadioBrowser", [](){return std::shared_ptr<RadioBrowser>(RadioBrowser::requestInstance(), [](RadioBrowser*){});})
} // namespace esp_brookesia::apps
