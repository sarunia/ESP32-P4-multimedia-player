#include "InternetRadio.hpp"
#include "RadioFavorites.hpp"
#include "nvs.h"
#include "esp_timer.h"
#include "RadioEngine.hpp"
#include "RadioPcmPolicy.hpp"
#include "RadioArtwork.hpp"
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
#define ESP_UTILS_LOG_TAG "BS:InternetRadio"
#include "esp_lib_utils.h"

#include "img_app_internetradio.hpp"

namespace esp_brookesia::apps {
namespace { lv_obj_t *art_canvas=nullptr,*art_fallback=nullptr; uint16_t* art_pixels=nullptr;
void refresh_artwork(){if(!art_canvas||!art_fallback||!art_pixels)return;int r=radio_artwork::poll(art_pixels);if(r>0){lv_obj_add_flag(art_fallback,LV_OBJ_FLAG_HIDDEN);lv_obj_clear_flag(art_canvas,LV_OBJ_FLAG_HIDDEN);lv_obj_invalidate(art_canvas);}else if(r<0){lv_obj_add_flag(art_canvas,LV_OBJ_FLAG_HIDDEN);lv_obj_clear_flag(art_fallback,LV_OBJ_FLAG_HIDDEN);}} }

namespace {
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
    const auto d=radio_artwork::diagnostics();
    using radio_artwork::Phase;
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

InternetRadio *InternetRadio::_instance = nullptr;

InternetRadio *InternetRadio::requestInstance(bool use_status_bar, bool use_navigation_bar)
{
    if (_instance == nullptr) {
        _instance = new InternetRadio(use_status_bar, use_navigation_bar);
    }
    return _instance;
}

InternetRadio::InternetRadio(bool use_status_bar, bool use_navigation_bar)
    : App("InternetRadio", &img_app_internetradio, true, use_status_bar, use_navigation_bar)
{
}

bool InternetRadio::init() { return true; }
bool InternetRadio::deinit() { return close(); }
bool InternetRadio::pause() { _pending=false; _paused=true; radio_engine::stop(); return true; }
bool InternetRadio::resume() { return true; }

bool InternetRadio::run() {
    radio_artwork::reset_diagnostics();
    _active_favorite=false;_favorite_station={};_favorites.clear();load_favorites();
    _paused=false; _muted=false; _exit_requested=false; _pending=false;  
    _favorite_notice_active=false;_favorite_notice_started=0;_bank_choice_started=0;
    _bank=1; _bank_choice=0; _station=0; _bank_generation=0; _highlight=0; _view=View::Info; _number_len=0; _number[0]=0; _clock_last[0]=0;_weather_icon_last.clear();
    radio_engine::mute(false); _stations.clear();
    _station_extent=nullptr;_station_first_row=0;_station_rows_updating=false;
    for(auto& row:_station_rows)row=nullptr;
    _calendar_pages.clear(); _calendar_index=0; _calendar_active=false; _calendar_visible=false;
    // Do not contend for I2S0. Radio is stopped before SD playback starts.
    if(openfm_engine::is_running()) openfm_engine::stop();
    sd_engine::stop();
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
    auto *heading=label(0,"INTERNET RADIO",0x00FF7B,&lv_font_montserrat_24);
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
    auto *bank_box=make_indicator("BANK", 0xFF69B4, _bank_pos_label, _bank_total_label, 194);
    lv_label_set_text(_bank_pos_label, "1");
    lv_label_set_text_fmt(_bank_total_label, "/ %u", (unsigned)radio_services::BANK_COUNT);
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
    lv_image_set_src(art_icon,&img_app_internetradio);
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
    }else ESP_LOGW("INET_ARTWORK","[ARTWORK] Display PSRAM allocation failed");
    radio_artwork::stop();
    auto *station_caption=label(72,"NAZWA STACJI",0x00FFFF,&lv_font_montserrat_16);
    _station_label=label(91,"-",0xFFD700,&lv_font_montserrat_26,true);
    label(130,"WYKONAWCA",0x00FFFF,&lv_font_montserrat_16);
    _artist=label(149,"-",0xC4FF00,&lv_font_montserrat_24,true);
    label(184,"TYTUL UTWORU",0x00FFFF,&lv_font_montserrat_16);
    _track=label(203,"-",0xC4FF00,&lv_font_montserrat_24,true);
    _audio_info=label(236,"-- kb/s | -- Hz | -- bit",0xFF00FF,&lv_font_montserrat_22,true);
    _status_label=label(263,"Ladowanie banku...",0xFFA600,&lv_font_montserrat_22,true);
    // Four diagnostic rows. Keep live buffer data separate from scrolling errors
    // so updating the percentage does not restart the text animation.
    _url_view=lv_obj_create(_info_view);
    lv_obj_remove_style_all(_url_view);
    lv_obj_set_size(_url_view,lv_pct(100),20);
    lv_obj_align(_url_view,LV_ALIGN_TOP_LEFT,0,290);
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
    _diag_buffer=label(310,"BUF: --",0x9CFF29,&lv_font_montserrat_16);
    lv_obj_set_width(_diag_buffer,lv_pct(43));
    lv_label_set_long_mode(_diag_buffer,LV_LABEL_LONG_CLIP);
    _diag_errors=label(310,"HTTP -- | R:0 | P:0",0xB0C4DE,&lv_font_montserrat_16,true);
    lv_obj_set_width(_diag_errors,lv_pct(55));
    lv_obj_align(_diag_errors,LV_ALIGN_TOP_RIGHT,0,310);
    _diag_session=label(330,"MIN/SR: --/--% | RX: -- | PCM: -- | MIN: -- | PRE: -- | SUM: --",0xB0C4DE,&lv_font_montserrat_16);
    lv_label_set_long_mode(_diag_session,LV_LABEL_LONG_CLIP);
    lv_label_set_recolor(_diag_session,true);
    _diag_times=label(350,"SESJA: --",0xB0C4DE,&lv_font_montserrat_16);
    lv_label_set_long_mode(_diag_times,LV_LABEL_LONG_CLIP);
    lv_label_set_recolor(_diag_times,true);
    label(374,"POGODA - PILA",0x00FFFF,&lv_font_montserrat_16);
    _weather_canvas=lv_canvas_create(_info_view);
    lv_canvas_set_buffer(_weather_canvas,_weather_pixels,48,48,LV_COLOR_FORMAT_RGB565);
    lv_obj_align(_weather_canvas,LV_ALIGN_TOP_LEFT,0,394);
    lv_obj_clear_flag(_weather_canvas,LV_OBJ_FLAG_CLICKABLE);
    radio_weather_icon::draw(_weather_pixels,"");
    _weather=label(394,"Pobieranie pogody...",0xFFFFFF,&lv_font_montserrat_22,true);
    _weather2=label(422,"-",0xB0C4DE,&lv_font_montserrat_16,true);
    lv_obj_set_x(_weather,60);lv_obj_set_x(_weather2,60);
    // Full-width calendar text; the viewport clips only the moving label.
    _date=label(446,"--",0xFFD700,&lv_font_montserrat_22,true);
    _calendar_view=lv_obj_create(_info_view);
    lv_obj_remove_style_all(_calendar_view);
    lv_obj_set_size(_calendar_view,lv_pct(100),24);
    lv_obj_align(_calendar_view,LV_ALIGN_TOP_LEFT,0,474);
    lv_obj_clear_flag(_calendar_view,LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_OVERFLOW_VISIBLE);
    _calendar=lv_label_create(_calendar_view);
    lv_obj_set_style_text_color(_calendar,lv_color_hex(0xFFFFFF),0);
    lv_obj_set_style_text_font(_calendar,&lv_font_montserrat_16,0);
    lv_obj_set_style_text_align(_calendar,LV_TEXT_ALIGN_LEFT,0);
    lv_label_set_long_mode(_calendar,LV_LABEL_LONG_CLIP);
    lv_obj_set_width(_calendar,LV_SIZE_CONTENT);
    lv_label_set_text(_calendar,"-");
    lv_obj_set_pos(_calendar,0,0);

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
    lv_obj_t *bank_minus = control("B-", bank_minus_event, &_bank_minus_label);
    lv_obj_t *bank_plus = control("B+", bank_plus_event, &_bank_plus_label);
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
    // New right row, directly below B-/B+ and above the original footer.
    auto* fav_row=lv_obj_create(right);lv_obj_remove_style_all(fav_row);
    lv_obj_set_size(fav_row,lv_pct(100),48);lv_obj_clear_flag(fav_row,LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_flex_flow(fav_row,LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(fav_row,LV_FLEX_ALIGN_SPACE_BETWEEN,LV_FLEX_ALIGN_END,LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_right(fav_row,5,0);lv_obj_set_style_pad_column(fav_row,0,0);
    auto* fav_view=lv_button_create(fav_row);lv_obj_set_size(fav_view,0,48);
    lv_obj_set_style_pad_all(fav_view,2,0);
    lv_obj_set_style_bg_color(fav_view,lv_color_hex(0x183A58),0);
    _favorite_view_label=lv_label_create(fav_view);lv_label_set_text(_favorite_view_label,"LISTA ULUBIONYCH");
    lv_obj_set_style_text_color(_favorite_view_label,lv_color_hex(0xFFD700),0);lv_obj_center(_favorite_view_label);
    lv_obj_add_event_cb(fav_view,favorite_view_event,LV_EVENT_CLICKED,this);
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
    lv_obj_set_width(bank_plus,key_w);
    lv_obj_set_width(bank_minus,key_w);
    lv_obj_set_width(fav_add,key_w);
    lv_obj_set_size(fav_view,lv_obj_get_width(view_button),lv_obj_get_height(view_button));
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
    radio_services::start();
    if(radio_services::running())load_bank(radio_services::saved_bank());
    else lv_label_set_text(_status_label,"Blad zadania danych");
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
size_t InternetRadio::count() const { return _stations.size(); }
size_t InternetRadio::list_count() const {return _view==View::Favorites?_favorites.size():count();}
const radio_services::Station* InternetRadio::active_station() const {
    if(_active_favorite)return &_favorite_station;
    return _station<count()?&_stations[_station]:nullptr;
}
size_t InternetRadio::favorite_index() const {
    const auto* active=active_station();
    if(active)for(size_t i=0;i<_favorites.size();++i)if(_favorites[i].url==active->url)return i;
    return _favorites.size();
}
void InternetRadio::favorite_notice(const std::string& text){
    set_text(_favorite_notice,text);
    _favorite_notice_started=lv_tick_get();
    _favorite_notice_active=!text.empty();
    ESP_LOGI("INET_RADIO","[FAVORITES] %s",text.c_str());
}
void InternetRadio::update_ui_timeouts(uint32_t now){
    if(_favorite_notice_active && now-_favorite_notice_started>=UI_TIMEOUT_MS){
        _favorite_notice_active=false;
        set_text(_favorite_notice,"");
    }
    if(_bank_choice && now-_bank_choice_started>=UI_TIMEOUT_MS){
        show_view(View::Info);
    }
}
void InternetRadio::load_favorites(){
    _favorites_loaded=false;
    nvs_handle_t h;auto e=nvs_open("inet_favorites",NVS_READONLY,&h);
    if(e==ESP_ERR_NVS_NOT_FOUND){_favorites_loaded=true;return;}
    if(e!=ESP_OK){ESP_LOGW("INET_RADIO","[FAVORITES] open error %s",esp_err_to_name(e));return;}
    size_t n=0;e=nvs_get_blob(h,"list",nullptr,&n);
    if(e==ESP_ERR_NVS_NOT_FOUND)_favorites_loaded=true;
    else if(e==ESP_OK&&n>=5&&n<=radio_favorites::blob_limit){
        std::vector<uint8_t> data(n);e=nvs_get_blob(h,"list",data.data(),&n);
        _favorites_loaded=e==ESP_OK&&radio_favorites::decode(data,_favorites);
    }
    nvs_close(h);ESP_LOGI("INET_RADIO","[FAVORITES] loaded=%u valid=%d",(unsigned)_favorites.size(),int(_favorites_loaded));
}
bool InternetRadio::save_favorites(const std::vector<radio_services::Station>& list){
    if(!_favorites_loaded){favorite_notice("Blad odczytu NVS - zapis zablokowany");return false;}
    std::vector<uint8_t> data;
    if(!radio_favorites::encode(list,data)){favorite_notice("Za dluga nazwa, URL lub lista");return false;}
    nvs_handle_t h;auto e=nvs_open("inet_favorites",NVS_READWRITE,&h);
    if(e==ESP_OK){e=nvs_set_blob(h,"list",data.data(),data.size());if(e==ESP_OK)e=nvs_commit(h);nvs_close(h);}
    if(e!=ESP_OK){favorite_notice(std::string("Blad zapisu NVS: ")+esp_err_to_name(e));return false;}
    return true;
}
void InternetRadio::add_favorite(){
    const auto* active=active_station();if(!active){favorite_notice("Brak wybranej stacji");return;}
    if(favorite_index()<_favorites.size()){favorite_notice("Stacja juz w ulubionych");return;}
    if(_favorites.size()>=radio_favorites::limit){favorite_notice("Lista pelna (99)");return;}
    auto list=_favorites;list.push_back(*active);
    if(!save_favorites(list))return;
    _favorites.swap(list);favorite_notice("Dodano do ulubionych: "+std::to_string(_favorites.size()));
    refresh_indicators();if(_view==View::Favorites){refresh_caption();set_text(_list_title,"LISTA ULUBIONYCH | "+std::to_string(_favorites.size())+"/99");render_rows();highlight(_favorites.size()-1);}
}
void InternetRadio::edit_favorite(int step){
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
void InternetRadio::favorite_add_event(lv_event_t* e){auto*s=static_cast<InternetRadio*>(lv_event_get_user_data(e));if(s&&!s->_exit_requested)s->add_favorite();}
void InternetRadio::favorite_view_event(lv_event_t* e){auto*s=static_cast<InternetRadio*>(lv_event_get_user_data(e));if(s&&!s->_exit_requested)s->show_view(s->_view==View::Favorites?View::Info:View::Favorites);}
void InternetRadio::favorite_delete_event(lv_event_t* e){auto*s=static_cast<InternetRadio*>(lv_event_get_user_data(e));if(s&&!s->_exit_requested)s->edit_favorite(0);}
void InternetRadio::favorite_up_event(lv_event_t* e){auto*s=static_cast<InternetRadio*>(lv_event_get_user_data(e));if(s&&!s->_exit_requested)s->edit_favorite(-1);}
void InternetRadio::favorite_down_event(lv_event_t* e){auto*s=static_cast<InternetRadio*>(lv_event_get_user_data(e));if(s&&!s->_exit_requested)s->edit_favorite(1);}
void InternetRadio::favorite_play_event(lv_event_t* e){auto*s=static_cast<InternetRadio*>(lv_event_get_user_data(e));if(s&&!s->_exit_requested&&s->_view==View::Favorites)s->commit();}
void InternetRadio::favorite_back_event(lv_event_t* e){auto*s=static_cast<InternetRadio*>(lv_event_get_user_data(e));if(s&&!s->_exit_requested&&s->_view==View::Favorites)s->show_view(View::Info);}
void InternetRadio::refresh_indicators()
{
    if(_active_favorite){const auto n=favorite_index();set_text(_station_pos_label,n<_favorites.size()?std::to_string(n+1):"--");set_text(_station_total_label,"/ "+std::to_string(_favorites.size()));set_text(_bank_pos_label,"F");set_text(_bank_total_label,"");return;}
    set_text(_station_pos_label, count() ? std::to_string(_station + 1) : "--");
    set_text(_station_total_label, count() ? "/ " + std::to_string(count()) : "/ --");
    set_text(_bank_pos_label, std::to_string(_bank));
    set_text(_bank_total_label, "/ " + std::to_string(radio_services::BANK_COUNT));
}
void InternetRadio::refresh_caption(){
    if (_bank_choice) set_text(_caption,"WYBOR BANKU | 1-"+std::to_string(radio_services::BANK_COUNT));
    else if(_view==View::Favorites)set_text(_caption,"ULUBIONE | "+std::to_string(_favorites.size())+"/99");
    else set_text(_caption,"WYBOR STACJI | 1-"+std::to_string(count()));
}
void InternetRadio::show_view(View view){
    _bank_choice=0;_view=view;_number_len=0;_number[0]=0;lv_obj_set_style_text_color(_input_label,lv_color_hex(0x00FFFF),0);refresh_caption();
    const bool fav=view==View::Favorites;
    set_text(_favorite_view_label,fav?"ODTWARZANIE / INFO":"LISTA ULUBIONYCH");
    set_text(_view_button_label,view==View::Stations?"ODTWARZANIE / INFO":"LISTA STACJI");
    if(fav){lv_obj_clear_flag(_favorite_controls,LV_OBJ_FLAG_HIDDEN);lv_obj_set_height(_station_list,440);}
    else {lv_obj_add_flag(_favorite_controls,LV_OBJ_FLAG_HIDDEN);lv_obj_set_height(_station_list,484);}
    if(view==View::Info){lv_obj_add_flag(_list_view,LV_OBJ_FLAG_HIDDEN);lv_obj_clear_flag(_info_view,LV_OBJ_FLAG_HIDDEN);const auto n=favorite_index();set_text(_input_label,_active_favorite?(n<_favorites.size()?std::to_string(n+1):"-"):(count()?std::to_string(_station+1):"-"));return;}
    lv_obj_add_flag(_info_view,LV_OBJ_FLAG_HIDDEN);lv_obj_clear_flag(_list_view,LV_OBJ_FLAG_HIDDEN);
    set_text(_list_title,fav?"LISTA ULUBIONYCH | "+std::to_string(_favorites.size())+"/99":"BANK "+std::to_string(_bank)+" | LISTA STACJI");
    _highlight=fav?(favorite_index()<_favorites.size()?favorite_index():0):_station;render_rows();highlight(_highlight);
}
void InternetRadio::render_rows()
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
            lv_obj_set_width(lab,lv_pct(100));
            lv_obj_set_style_pad_left(lab,58,0);
            lv_obj_set_style_text_font(lab,&lv_font_montserrat_16,0);
            lv_obj_set_style_text_color(lab,lv_color_hex(0xFFFFFF),0);
            // Avoid 99 simultaneous marquee animations. Selected row only.
            lv_label_set_long_mode(lab,LV_LABEL_LONG_CLIP);
            lv_obj_align(lab,LV_ALIGN_LEFT_MID,0,0);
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
    ESP_LOGI("INET_RADIO","[UI LIST] stations=%u pool=%u created=%d elapsed=%lld us",
        (unsigned)list_count(),(unsigned)STATION_ROW_POOL,int(created),(long long)(esp_timer_get_time()-began));
}
void InternetRadio::update_station_rows(bool force)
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
        if(idx>=list_count()){lv_obj_add_flag(row,LV_OBJ_FLAG_HIDDEN);continue;}
        lv_obj_set_pos(row,0,static_cast<int32_t>(idx*40));
        auto* num=lv_obj_get_child(row,0);
        auto* lab=lv_obj_get_child(row,1);
        lv_label_set_text_fmt(num,"%03u",static_cast<unsigned>(idx+1));
        lv_label_set_long_mode(lab,idx==_highlight?LV_LABEL_LONG_SCROLL_CIRCULAR:LV_LABEL_LONG_CLIP);
        set_text(lab,radio_parse::station_name((_view==View::Favorites?_favorites:_stations)[idx].name));
        lv_obj_set_style_bg_color(row,lv_color_hex(idx==_highlight?0x087FAF:0x183A58),0);
        lv_obj_clear_flag(row,LV_OBJ_FLAG_HIDDEN);
    }
    _station_rows_updating=false;
}
void InternetRadio::station_scroll_event(lv_event_t* e)
{
    auto* s=static_cast<InternetRadio*>(lv_event_get_user_data(e));
    if(s&&!s->_exit_requested&&s->_view!=View::Info)s->update_station_rows();
}
void InternetRadio::highlight(size_t i)
{
    if(!list_count()){set_text(_input_label,"-");return;}
    _highlight=std::min(i,list_count()-1);
    if(_view!=View::Info&&_station_extent){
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
void InternetRadio::load_bank(int b){_active_favorite=false;_favorite_station={};radio_artwork::stop();refresh_artwork();_bank_choice=0;_bank=(b-1+radio_services::BANK_COUNT)%radio_services::BANK_COUNT+1;_stations.clear();_station=0;_pending=false;_paused=false;radio_engine::stop();radio_services::request_bank(_bank);set_text(_station_label,"-");set_text(_artist,"-");set_text(_track,"-");refresh_indicators();set_text(_status_label,"Ladowanie banku...");set_text(_diag_url,"URL: --");set_text(_diag_buffer,"BUF: --");set_text(_diag_errors,"HTTP -- | R:0 | P:0");update_buffer_line(_diag_session,radio_engine::Info{});update_artwork_line(_diag_times,"--:--:--");show_view(View::Info);}
void InternetRadio::start_station(size_t n){if(n>=count())return;_active_favorite=false;_station=n;radio_services::save_selection(_bank,n);start_selected(_stations[n]);}
void InternetRadio::start_favorite(size_t n){if(n>=_favorites.size())return;_favorite_station=_favorites[n];_active_favorite=true;start_selected(_favorite_station);}
void InternetRadio::start_selected(const radio_services::Station& station){radio_artwork::stop();refresh_artwork();_pending=true;_paused=false;radio_engine::stop();set_text(_station_label,radio_parse::station_name(station.name));set_text(_artist,"-");set_text(_track,"-");set_text(_audio_info,"-- kb/s | -- Hz | -- bit");set_text(_status_label,"Laczenie...");set_diag_url("URL: "+station.url);set_text(_diag_buffer,"BUF: --");set_text(_diag_errors,"HTTP -- | R:0 | P:0");update_buffer_line(_diag_session,radio_engine::Info{});update_artwork_line(_diag_times,"--:--:--");refresh_indicators();set_text(_play_label,LV_SYMBOL_PAUSE);show_view(View::Info);}
void InternetRadio::next(int step){
    if(_active_favorite){const size_t n=_favorites.size();if(!n)return;const auto i=favorite_index();start_favorite(i<n?(i+n+step)%n:(step<0?n-1:0));}
    else if(count())start_station((_station+count()+step)%count());
}
void InternetRadio::show_bank_choice(int bank){
    show_view(View::Info);
    _bank_choice=bank;
    _bank_choice_started=lv_tick_get();
    refresh_caption();
    set_text(_input_label,std::to_string(bank));
    lv_obj_set_style_text_color(_input_label,lv_color_hex(0xFF69B4),0);
}
void InternetRadio::choose_bank(int step){
    const int n=radio_services::BANK_COUNT;
    const int base=_bank_choice?_bank_choice:_bank;
    show_bank_choice((base-1+step+n)%n+1);
}
void InternetRadio::commit(){
    if (_bank_choice) {
        const int chosen=_bank_choice;
        _bank_choice=0;
        if(chosen==_bank){if(_active_favorite&&count())start_station(std::min(_station,count()-1));else show_view(View::Info);}
        else load_bank(chosen);
        return;
    }
    if(_view==View::Favorites){size_t n=_highlight;if(_number_len){unsigned v=atoi(_number);if(!v||v>_favorites.size())return;n=v-1;}start_favorite(n);return;}
    if(_view==View::Info&&_active_favorite){const auto n=favorite_index();if(n<_favorites.size())start_favorite(n);else start_selected(_favorite_station);return;}
    if (!count()) { return; }
    size_t n = (_view == View::Info) ? _station : _highlight;
    if (_number_len) {
        unsigned v = atoi(_number);
        if (!v || v > count()) { return; }
        n = v - 1;
    }
    start_station(n);
}
void InternetRadio::append_digit(char d){if(_view==View::Info)show_view(_active_favorite?View::Favorites:View::Stations);if(_number_len>=2)_number_len=0;_number[_number_len++]=d;_number[_number_len]=0;unsigned n=atoi(_number);if(n&&n<=list_count())highlight(n-1);set_text(_input_label,_number);}
void InternetRadio::view_event(lv_event_t*e){auto*s=static_cast<InternetRadio*>(lv_event_get_user_data(e));if(s&&!s->_exit_requested)s->show_view(s->_view==View::Stations?View::Info:View::Stations);}
void InternetRadio::bank_plus_event(lv_event_t*e){auto*s=static_cast<InternetRadio*>(lv_event_get_user_data(e));if(s&&!s->_exit_requested)s->choose_bank(1);}
void InternetRadio::bank_minus_event(lv_event_t*e){auto*s=static_cast<InternetRadio*>(lv_event_get_user_data(e));if(s&&!s->_exit_requested)s->choose_bank(-1);}
void InternetRadio::station_row_event(lv_event_t*e){
    auto*s=static_cast<InternetRadio*>(lv_event_get_user_data(e));
    if(!s||s->_exit_requested||s->_station_rows_updating)return;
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
void InternetRadio::keypad_event(lv_event_t*e){auto*s=static_cast<InternetRadio*>(lv_event_get_user_data(e));if(!s||s->_exit_requested)return;auto *m=static_cast<lv_obj_t*>(lv_event_get_target(e));auto*t=lv_buttonmatrix_get_button_text(m,lv_buttonmatrix_get_selected_button(m));if(!t)return;if(!strcmp(t,"OK")){s->commit();return;}if(s->_bank_choice){if(!strcmp(t,"C"))s->show_view(View::Info);return;}if(t[0]>='0'&&t[0]<='9'&&!t[1]){s->append_digit(t[0]);return;}s->_number_len=0;s->_number[0]=0;lv_obj_set_style_text_color(s->_input_label,lv_color_hex(0x00FFFF),0);if(!strcmp(t,"C")){s->show_view(View::Info);return;}if(!strcmp(t,LV_SYMBOL_LEFT)){s->next(-1);return;}if(!strcmp(t,LV_SYMBOL_RIGHT)){s->next(1);return;}bool up=!strcmp(t,LV_SYMBOL_UP),down=!strcmp(t,LV_SYMBOL_DOWN);if(!up&&!down)return;if(s->_view==View::Info){s->show_view(s->_active_favorite?View::Favorites:View::Stations);}auto n=s->list_count();if(n)s->highlight((s->_highlight+(up?n-1:1))%n);}
void InternetRadio::volume_event(lv_event_t *e){auto*s=static_cast<InternetRadio*>(lv_event_get_user_data(e));if(!s||s->_exit_requested)return;int v=lv_slider_get_value(s->_volume_slider);board_codec_volume_set(v,nullptr);lv_label_set_text_fmt(s->_volume_label,"GLOSNOSC %d%%",v);}
void InternetRadio::mute_event(lv_event_t*e){auto*s=static_cast<InternetRadio*>(lv_event_get_user_data(e));if(!s||s->_exit_requested)return;s->_muted=!s->_muted;radio_engine::mute(s->_muted);set_text(s->_mute_label,s->_muted?LV_SYMBOL_MUTE:LV_SYMBOL_VOLUME_MAX);lv_obj_set_style_text_color(s->_mute_label,lv_color_hex(s->_muted?0xFFA600:0x00FFFF),0);}
void InternetRadio::playback_event(lv_event_t*e){auto*s=static_cast<InternetRadio*>(lv_event_get_user_data(e));if(!s||s->_exit_requested||!s->active_station())return;if(s->_pending||radio_engine::running()){s->_pending=false;s->_paused=true;radio_engine::stop();set_text(s->_play_label,LV_SYMBOL_PLAY);}else if(s->_active_favorite)s->start_selected(s->_favorite_station);else s->start_station(s->_station);}
void InternetRadio::exit_event(lv_event_t*e){auto*s=static_cast<InternetRadio*>(lv_event_get_user_data(e));if(s)s->request_exit();}
void InternetRadio::request_exit(){radio_artwork::stop();_exit_requested=true;_pending=false;radio_engine::stop();radio_services::stop();set_text(_status_label,"Zamykanie radia...");}
// Calendar pages are refreshed without interrupting the currently displayed item.
void InternetRadio::update_calendar_pages(const radio_services::Data &data) {
    std::vector<std::string> pages;
    pages.push_back(display_text(data.calendar2));
    for (const auto &entry : data.calendar_details) {
        if (!entry.empty()) { pages.push_back(display_text(entry)); }
    }
    if (pages != _calendar_pages) { _calendar_pages = std::move(pages); }
}

void InternetRadio::begin_calendar_page(uint32_t now) {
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

void InternetRadio::set_diag_url(const std::string& text) {
    if(!_diag_url || text==lv_label_get_text(_diag_url))return;
    lv_label_set_text(_diag_url,text.c_str());
    _url_visible=false;
    lv_obj_set_x(_diag_url,0);
}
void InternetRadio::update_diag_url(uint32_t now) {
    if(!_url_view || !_diag_url)return;
    if(_view!=View::Info){_url_visible=false;return;}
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
void InternetRadio::calendar_timer_cb(lv_timer_t *timer) {
    auto *s=static_cast<InternetRadio*>(lv_timer_get_user_data(timer));
    if (!s || s->_exit_requested || !s->_calendar_view) { return; }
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

void InternetRadio::status_timer_cb(lv_timer_t*t){auto*s=static_cast<InternetRadio*>(lv_timer_get_user_data(t));if(!s)return;s->update_clock();if(s->_exit_requested){if(!radio_engine::running()&&!radio_services::running())s->notifyCoreClosed();return;}s->update_ui_timeouts(lv_tick_get());int vol=std::max(0,std::min(100,board_codec_volume_get()));if(lv_slider_get_value(s->_volume_slider)!=vol){lv_slider_set_value(s->_volume_slider,vol,LV_ANIM_OFF);lv_label_set_text_fmt(s->_volume_label,"GLOSNOSC %d%%",vol);}auto data=radio_services::snapshot();if(s->_weather_icon_last!=data.weather_icon){s->_weather_icon_last=data.weather_icon;radio_weather_icon::draw(s->_weather_pixels,data.weather_icon);lv_obj_invalidate(s->_weather_canvas);}set_text(s->_weather,data.weather);set_text(s->_weather2,data.weather_details.empty()?"-":data.weather_details[(lv_tick_get()/10000)%data.weather_details.size()]);set_text(s->_date,data.date);s->update_calendar_pages(data);if(data.bank==s->_bank&&data.generation!=s->_bank_generation){s->_bank_generation=data.generation;s->_stations=data.stations;s->refresh_caption();if(s->_active_favorite){/* Bank update must not interrupt favorite playback. */}else if(s->count()&&!s->_paused){const int choice=s->_bank_choice;const uint32_t choice_started=s->_bank_choice_started;const bool fav_view=s->_view==View::Favorites;s->start_station(std::min(radio_services::saved_station(s->_bank),s->count()-1));if(choice){s->show_bank_choice(choice);s->_bank_choice_started=choice_started;}else if(fav_view)s->show_view(View::Favorites); }else { if(s->_view==View::Stations){s->render_rows();s->highlight(s->_station);} set_text(s->_status_label,"Brak banku / stacji"); }}if(s->_pending){if(!radio_engine::running()&&!openfm_engine::is_running()&&!sd_engine::running()){s->_pending=false;const auto* active=s->active_station();if(!active)return;ESP_LOGI("INET_RADIO","[SELECT] bank=%d station=%u favorite=%d name=%s",s->_bank,(unsigned)(s->_station+1),int(s->_active_favorite),radio_parse::station_name(active->name).c_str());if(!radio_engine::start(active->url))set_text(s->_status_label,"Blad uruchomienia silnika");}return;}const auto* active=s->active_station();if(!active)return;auto i=radio_engine::info();
    if(!s->_paused && radio_engine::running() && i.rate && art_canvas){const auto key=station_key(i.artist+" "+i.title);
        const bool station_meta=!key.empty()&&(key==station_key(i.icy_name)||key==station_key(i.icy_description)||key==station_key(active->name));
        if(station_meta)radio_artwork::request("","");
        else radio_artwork::request(i.artist,i.title);
        refresh_artwork();}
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
    set_text(s->_artist,i.artist.empty()?"-":i.artist);set_text(s->_track,i.title.empty()?"-":i.title);if(i.rate){char b[128];const std::string br=i.bitrate?std::to_string(i.bitrate/1000):"--";snprintf(b,sizeof(b),"%s kb/s | %u Hz | %u bit | %s",br.c_str(),(unsigned)i.rate,(unsigned)i.bits,i.format.c_str());set_text(s->_audio_info,b);}set_text(s->_status_label,s->_paused?"Pauza":i.status);set_text(s->_play_label,radio_engine::running()?LV_SYMBOL_PAUSE:LV_SYMBOL_PLAY);}
void InternetRadio::update_clock()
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
bool InternetRadio::back(){request_exit();return true;}
bool InternetRadio::close(){radio_artwork::stop();art_canvas=nullptr;art_fallback=nullptr;radio_engine::stop();radio_services::stop();_pending=false;if(_status_timer){lv_timer_delete(_status_timer);_status_timer=nullptr;}if(_calendar_timer){lv_timer_delete(_calendar_timer);_calendar_timer=nullptr;}_favorite_notice_active=false;_bank_choice=0;_favorite_controls=nullptr;_favorite_notice=nullptr;_favorite_view_label=nullptr;_favorite_add_label=nullptr;_station_extent=nullptr;for(auto& row:_station_rows)row=nullptr;_url_view=nullptr;_diag_url=nullptr;_diag_times=nullptr;_url_visible=false;_calendar_view=nullptr;_calendar=nullptr;_calendar_pages.clear();_clock_canvas=nullptr;_weather_canvas=nullptr;return true;}
ESP_UTILS_REGISTER_PLUGIN_WITH_CONSTRUCTOR(systems::base::App, InternetRadio, "InternetRadio", [](){return std::shared_ptr<InternetRadio>(InternetRadio::requestInstance(), [](InternetRadio*){});})
} // namespace esp_brookesia::apps
