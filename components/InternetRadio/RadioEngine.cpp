#include "RadioEngine.hpp"
#include "RadioOggFlac.hpp"
#include "RadioPlaylist.hpp"
#include "RadioParsers.hpp"
#include "SDAudioEngine.hpp"
#include "esp_http_client.h"
#include "esp_crt_bundle.h"
#include "esp_timer.h"
#include "OpenFmEngine.hpp"
#include "board.h"
#include "driver/i2s_std.h"
#include "driver/gpio.h"
#include "driver/rtc_io.h"
#include "esp_audio_simple_dec_default.h"
#include "impl/esp_aac_dec.h"
#include "impl/esp_mp3_dec.h"
#include "impl/esp_flac_dec.h"
#include "impl/esp_pcm_dec.h"
#include "esp_audio_dec_reg.h"
#include "esp_audio_simple_dec_reg.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/stream_buffer.h"
#include <atomic>
#include <mutex>
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <memory>
#include <new>
#include <cctype>
#include <cstdlib>
#include <utility>
namespace radio_engine {
namespace {
constexpr char TAG[]="INET_RADIO";
std::atomic<bool> active{false}, stopping{false}, muted{false};
std::mutex lock; Info current;
void state(const char *msg){std::lock_guard<std::mutex>g(lock);current.status=msg;}
constexpr size_t DMA_DESCRIPTORS=8, DMA_FRAMES=256;
i2s_chan_handle_t tx=nullptr; bool enabled=false; uint32_t rate=0; int gain=0;
// Conservative starvation detector: if no new PCM was accepted for longer
// than the entire DMA ring plus one write chunk and a scheduling margin,
// the previously submitted PCM cannot still cover playback. Not a hardware ISR counter.
int64_t last_pcm_write=0;
bool gap_reported=false;
void check_pcm_gap(){
    if(stopping||!enabled||!rate||!last_pcm_write||gap_reported)return;
    const int64_t limit=(DMA_DESCRIPTORS*DMA_FRAMES+128)*1000000LL/rate+2000;
    const int64_t gap=esp_timer_get_time()-last_pcm_write;
    if(gap>limit){
        gap_reported=true;
        {std::lock_guard<std::mutex>g(lock);++current.pcm_gaps;}
        ESP_LOGW(TAG,"PCM supply gap: %lld us (DMA reserve bound %lld us)",(long long)gap,(long long)limit);
    }
}
void pcm_written(){last_pcm_write=esp_timer_get_time();gap_reported=false;}
void close_dac(){if(tx){if(enabled)i2s_channel_disable(tx);i2s_del_channel(tx);tx=nullptr; for(auto p:{GPIO_NUM_2,GPIO_NUM_3,GPIO_NUM_4})gpio_reset_pin(p);}enabled=false;rate=0;gain=0;last_pcm_write=0;gap_reported=false;}
bool open_dac(uint32_t hz){close_dac();for(auto p:{GPIO_NUM_2,GPIO_NUM_3,GPIO_NUM_4}){rtc_gpio_hold_dis(p);rtc_gpio_deinit(p);gpio_hold_dis(p);gpio_reset_pin(p);gpio_sleep_sel_dis(p);}i2s_chan_config_t c=I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_0,I2S_ROLE_MASTER);c.dma_desc_num=DMA_DESCRIPTORS;c.dma_frame_num=DMA_FRAMES;c.auto_clear=true;if(i2s_new_channel(&c,&tx,nullptr)!=ESP_OK)return false;i2s_std_config_t cfg{};cfg.clk_cfg=I2S_STD_CLK_DEFAULT_CONFIG(hz);cfg.clk_cfg.mclk_multiple=I2S_MCLK_MULTIPLE_256;cfg.slot_cfg=I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_16BIT,I2S_SLOT_MODE_STEREO);cfg.gpio_cfg.mclk=I2S_GPIO_UNUSED;cfg.gpio_cfg.bclk=GPIO_NUM_2;cfg.gpio_cfg.ws=GPIO_NUM_3;cfg.gpio_cfg.dout=GPIO_NUM_4;cfg.gpio_cfg.din=I2S_GPIO_UNUSED;if(i2s_channel_init_std_mode(tx,&cfg)!=ESP_OK){close_dac();return false;}for(auto p:{GPIO_NUM_2,GPIO_NUM_3,GPIO_NUM_4}){gpio_set_drive_capability(p,GPIO_DRIVE_CAP_3);gpio_sleep_sel_dis(p);}if(i2s_channel_enable(tx)!=ESP_OK){close_dac();return false;}enabled=true;rate=hz;ESP_LOGI(TAG,"I2S0 stereo 16-bit, %lu Hz GPIO2/3/4",(unsigned long)hz);return true;}
bool pcm(const uint8_t *p,size_t n,const esp_audio_simple_dec_info_t&i){if(!i.sample_rate||i.sample_rate>192000||i.channel<1||i.channel>2||(i.bits_per_sample!=16&&i.bits_per_sample!=24&&i.bits_per_sample!=32))return false;size_t b=i.bits_per_sample/8,frame=b*i.channel;if(n%frame)return false;if(!enabled||rate!=i.sample_rate)if(!open_dac(i.sample_rate))return false;int16_t out[256];while(n&&!stopping){size_t frames=std::min<size_t>(128,n/frame);int vol=muted?0:std::max(0,std::min(100,board_codec_volume_get()));int target=vol*vol*65536/10000;for(size_t f=0;f<frames;++f){if(!vol)gain=0;else if(gain<target)gain=std::min(target,gain+256);else if(gain>target)gain=std::max(target,gain-256);for(int ch=0;ch<2;++ch){auto s=p+f*frame+(i.channel==1?0:ch)*b;int32_t v=0;if(b==2){int16_t x;memcpy(&x,s,2);v=int32_t(x)*65536;}else if(b==3){uint32_t x=uint32_t(s[0])<<8|uint32_t(s[1])<<16|uint32_t(s[2])<<24;memcpy(&v,&x,4);}else memcpy(&v,s,4);out[f*2+ch]=int16_t(int64_t(v)*gain/4294967296LL);}}size_t sent=0,len=frames*4;while(sent<len&&!stopping){size_t done=0;check_pcm_gap();auto result=i2s_channel_write(tx,(uint8_t*)out+sent,len-sent,&done,1000);if(done){pcm_written();sent+=done;}if(result!=ESP_OK||!done){check_pcm_gap();return false;}}if(stopping)return false;p+=frames*frame;n-=frames*frame;{std::lock_guard<std::mutex>g(lock);current.rate=i.sample_rate;current.bits=i.bits_per_sample;if(i.bitrate>=1000 && i.bitrate<=50000000)current.bitrate=i.bitrate;}}return !stopping;}
struct Headers {std::string type;int interval=0;unsigned bitrate=0;std::string location;};
esp_err_t event(esp_http_client_event_t*e){if(e->event_id==HTTP_EVENT_ON_HEADER&&e->header_key&&e->header_value){auto*h=static_cast<Headers*>(e->user_data);std::string k=e->header_key;std::transform(k.begin(),k.end(),k.begin(),[](unsigned char c){return std::tolower(c);});if(k=="location")h->location=e->header_value;else if(k=="content-type")h->type=e->header_value;else if(k=="icy-metaint")h->interval=atoi(e->header_value);else if(k=="icy-br")h->bitrate=atoi(e->header_value)*1000U;}return ESP_OK;}
void metadata(const std::string &block) {
    std::string artist, title;
    if (!radio_parse::icy_title(block, artist, title)) return;
    std::lock_guard<std::mutex> guard(lock);
    current.artist = std::move(artist);
    current.title = std::move(title);
}
struct Network {
    esp_http_client_handle_t http=nullptr;
    StreamBufferHandle_t buffer=nullptr;
    int interval=0;
    bool ogg=false;
    std::string prefix;
    std::atomic<bool> cancel{false}, done{false}, format_error{false};
    std::atomic<int64_t> last_network{0};
    std::atomic<uint64_t> received_bytes{0};
    // INT_MAX is the sentinel for no failed read yet; zero denotes end/no data.
    std::atomic<int> read_result{2147483647};
    const char* ogg_error=nullptr; // static string from demux, read only after done
};
bool cancelled(const Network& net){return stopping||net.cancel;}
bool read_exact(Network& net,char* p,int n){
    while(n&&!cancelled(net)){
        int k=esp_http_client_read(net.http,p,n);
        if(k<=0){if(!cancelled(net))net.read_result=k;return false;}
        net.received_bytes.fetch_add(static_cast<uint64_t>(k),std::memory_order_relaxed);
        net.last_network=esp_timer_get_time();p+=k;n-=k;
    }
    return n==0;
}
void network_task(void* arg){
    auto& net=*static_cast<Network*>(arg);
    uint8_t chunk[4096];
    int left=net.interval;
    RadioOggFlac demux;
    auto sink=[&](const uint8_t* p,size_t n){
        size_t sent=0;
        while(sent<n&&!cancelled(net)){
            sent+=xStreamBufferSend(net.buffer,p+sent,n-sent,pdMS_TO_TICKS(50));
        }
        return sent==n;
    };
    if(!net.prefix.empty()){
        const auto* p=reinterpret_cast<const uint8_t*>(net.prefix.data());
        bool ok=net.ogg?demux.feed(p,net.prefix.size(),sink):sink(p,net.prefix.size());
        if(!ok){net.ogg_error=demux.error();net.format_error=!cancelled(net);net.done=true;vTaskDelete(nullptr);return;}
        if(net.interval>0)left-=static_cast<int>(net.prefix.size());
    }
    while(!cancelled(net)){
        int want=sizeof(chunk);
        if(net.interval>0){
            if(left==0){
                unsigned char len=0;
                if(!read_exact(net,reinterpret_cast<char*>(&len),1))break;
                std::string m(size_t(len)*16,'\0');
                if(!m.empty()&&!read_exact(net,&m[0],static_cast<int>(m.size())))break;
                metadata(m);
                left=net.interval;
            }
            want=std::min(want,left);
        }
        int n=esp_http_client_read(net.http,reinterpret_cast<char*>(chunk),want);
        if(n<=0){if(!cancelled(net))net.read_result=n;ESP_LOGW(TAG,"HTTP read ended: %d",n);break;}
        net.received_bytes.fetch_add(static_cast<uint64_t>(n),std::memory_order_relaxed);
        net.last_network=esp_timer_get_time();
        if(net.interval>0)left-=n;
        if(net.ogg){
            if(!demux.feed(chunk,static_cast<size_t>(n),sink)){
                if(!cancelled(net)){
                    net.ogg_error=demux.error();
                    net.format_error=true;
                    ESP_LOGE(TAG,"OGG ERROR: %s serial=%08lx seq=%lu prev=%lu flags=%02x continued=%u mapping=%u",
                             demux.error(),static_cast<unsigned long>(demux.page_serial()),
                             static_cast<unsigned long>(demux.page_sequence()),
                             static_cast<unsigned long>(demux.previous_sequence()),demux.flags(),
                             static_cast<unsigned>(demux.continued_packet()),
                             static_cast<unsigned>(demux.mapping_size()));
                    ESP_LOG_BUFFER_HEX_LEVEL(TAG,demux.mapping_prefix(),9,ESP_LOG_ERROR);
                }
                break;
            }
        } else if(!sink(chunk,static_cast<size_t>(n))){
            break;
        }
    }
    net.done=true;
    vTaskDelete(nullptr);
}
const char* session(const std::string& url, bool& stable, unsigned candidate_skip){
    esp_http_client_handle_t h=nullptr;
    esp_audio_simple_dec_handle_t dec=nullptr;
    esp_audio_type_t owned=ESP_AUDIO_TYPE_UNSUPPORT;
    uint8_t *in=nullptr,*out=nullptr,*storage=nullptr;
    const char* err="Koniec transmisji - PLAY";
    Headers headers;
    Network net;
    StaticStreamBuffer_t buffer_control{};
    bool net_started=false;
    std::string error_detail;
    int64_t last_sample=0;
    int64_t session_start=0, speed_sample=0;
    uint64_t speed_bytes=0, audio_us=0, fill_sum=0, fill_samples=0;
    uint32_t fill_min=100;
    bool playback_started=false;
    auto sample_buffer=[&](bool force=false){
        const int64_t now=esp_timer_get_time();
        if(!force && now-last_sample<250000)return;
        last_sample=now;
        const auto available=static_cast<uint32_t>(xStreamBufferBytesAvailable(net.buffer));
        std::lock_guard<std::mutex>g(lock);
        current.buffer_bytes=available;
        if(playback_started && current.buffer_capacity){
            const uint32_t percent=static_cast<uint32_t>(uint64_t(available)*100/current.buffer_capacity);
            fill_min=std::min(fill_min,percent);fill_sum+=percent;++fill_samples;
            current.buffer_min_percent=fill_min;
            current.buffer_avg_percent=static_cast<uint32_t>(fill_sum/fill_samples);
            current.buffer_stats_valid=true;
        }
        if(session_start){
            current.session_seconds=static_cast<uint32_t>((now-session_start)/1000000);
            current.audio_seconds=static_cast<uint32_t>(audio_us/1000000);
            if(now-speed_sample>=3000000){
                const uint64_t total=net.received_bytes.load(std::memory_order_relaxed);
                current.network_kbps=static_cast<uint32_t>((total-speed_bytes)*8000ULL/static_cast<uint64_t>(now-speed_sample));
                current.network_sample_valid=true;
                speed_bytes=total;speed_sample=now;
            }
        }
    };
    do {
        if(openfm_engine::is_running()||sd_engine::running()){err="I2S0 zajete";break;}
        bool ogg=false,aac=false,mp3=false,flac=false;
        std::vector<std::pair<std::string,unsigned>> pending{{url,0}};
        std::vector<std::string> visited;
        bool selected=false;
        while(!pending.empty()&&!stopping&&visited.size()<24){
            auto item=std::move(pending.back());pending.pop_back();
            std::string address=std::move(item.first);
            if(std::find(visited.begin(),visited.end(),address)!=visited.end())continue;
            visited.push_back(address);
            if(h){esp_http_client_close(h);esp_http_client_cleanup(h);h=nullptr;}
            headers=Headers{};net.prefix.clear();
            bool connected=false;
            for(int r=0;r<6&&!stopping;++r){
                if(h){esp_http_client_close(h);esp_http_client_cleanup(h);h=nullptr;}
                headers=Headers{};
                error_detail.clear();
                {std::lock_guard<std::mutex>g(lock);current.url=address;current.http_status=0;}
                esp_http_client_config_t c{};
                c.url=address.c_str();c.timeout_ms=5000;c.crt_bundle_attach=esp_crt_bundle_attach;
                c.disable_auto_redirect=true;c.event_handler=event;c.user_data=&headers;
                c.user_agent="ESP32-P4 Internet Radio";
                ESP_LOGI(TAG,"Connecting: %s",address.substr(0,address.find('?')).c_str());
                h=esp_http_client_init(&c);
                if(!h){err="Blad HTTP";break;}
                esp_http_client_set_header(h,"Icy-MetaData","1");
                esp_http_client_set_header(h,"Accept-Encoding","identity");
                auto result=esp_http_client_open(h,0);
                if(result!=ESP_OK){ESP_LOGW(TAG,"HTTP open error: %s",esp_err_to_name(result));err="Blad polaczenia z serwerem";error_detail=esp_err_to_name(result);break;}
                esp_http_client_fetch_headers(h);
                int status=esp_http_client_get_status_code(h);
                {std::lock_guard<std::mutex>g(lock);current.http_status=status;}
                if(status!=200)error_detail="HTTP "+std::to_string(status);
                ESP_LOGI(TAG,"HTTP status %d, type=%s, ICY interval=%d",status,headers.type.c_str(),headers.interval);
                if(status==301||status==302||status==303||status==307||status==308){
                    auto target=radio_playlist::resolve(address,radio_playlist::trim(headers.location));
                    if(!radio_playlist::http(target)||target.size()>2048||target.find_first_of(" \t\r\n")!=std::string::npos||target==address){err="Blad przekierowania";break;}
                    ESP_LOGI(TAG,"Redirect %d -> %s",status,target.substr(0,target.find('?')).c_str());
                    address=std::move(target);continue;
                }
                connected=status==200;
                if(!connected)err=status==403?"HTTP 403 - odmowa dostepu":"Blad odpowiedzi HTTP";
                break;
            }
            if(!connected)continue;
            auto type=radio_playlist::lower(headers.type);
            bool list=radio_playlist::playlist_type(type)||radio_playlist::playlist_url(address);
            bool audio=type.find("ogg")!=std::string::npos||type.find("aac")!=std::string::npos||type.find("mpeg")!=std::string::npos||type.find("mp3")!=std::string::npos||type.find("flac")!=std::string::npos;
            // Sniff unlabelled/text responses without losing initial audio bytes.
            if(!list&&!audio&&headers.interval==0){
                char first[512];int n=esp_http_client_read(h,first,sizeof(first));
                if(n>0){net.prefix.assign(first,n);list=radio_playlist::looks_like(net.prefix);}
            }
            if(list){
                if(item.second>=4){err="Za duzo poziomow playlist";continue;}
                std::string body=std::move(net.prefix);net.prefix.clear();
                char part[1024];bool complete=false;
                while(!stopping&&body.size()<=32768){
                    int n=esp_http_client_read(h,part,sizeof(part));
                    if(n<0)break;
                    if(n==0){complete=esp_http_client_is_complete_data_received(h);break;}
                    body.append(part,n);
                }
                if(!complete||body.size()>32768){err="Blad pobrania playlisty";continue;}
                auto result=radio_playlist::parse(std::move(body),address);
                if(result.hls){err="HLS nieobslugiwany";continue;}
                ESP_LOGI(TAG,"Playlist: %u candidate streams",static_cast<unsigned>(result.urls.size()));
                err="Brak dostepnego strumienia playlisty";
                for(auto it=result.urls.rbegin();it!=result.urls.rend();++it)pending.emplace_back(*it,item.second+1);
                continue;
            }
            ogg=type.find("ogg")!=std::string::npos;
            aac=!ogg&&type.find("aac")!=std::string::npos;
            mp3=!ogg&&(type.find("mpeg")!=std::string::npos||type.find("mp3")!=std::string::npos);
            flac=ogg||type.find("flac")!=std::string::npos;
            if(!aac&&!mp3&&!flac){
                auto low=radio_playlist::lower(address);
                ogg=net.prefix.compare(0,4,"OggS")==0||low.find(".flac.ogg")!=std::string::npos;
                flac=ogg||net.prefix.compare(0,4,"fLaC")==0||low.find(".flac")!=std::string::npos;
                aac=!flac&&low.find(".aac")!=std::string::npos;
                mp3=!flac&&!aac&&(net.prefix.compare(0,3,"ID3")==0||low.find(".mp3")!=std::string::npos);
            }
            if(!aac&&!mp3&&!flac){err="Format strumienia nieobslugiwany";continue;}
            if(candidate_skip && item.second>0 && !pending.empty()){--candidate_skip;continue;}
            selected=true;error_detail.clear();break;
        }
        if(!selected||stopping)break;
        err="Koniec transmisji - PLAY";
        esp_audio_simple_dec_cfg_t cfg{};
        esp_aac_dec_cfg_t ac=ESP_AAC_DEC_CONFIG_DEFAULT();ac.aac_plus_enable=true;
        cfg.dec_type=aac?ESP_AUDIO_SIMPLE_DEC_TYPE_AAC:flac?ESP_AUDIO_SIMPLE_DEC_TYPE_FLAC:ESP_AUDIO_SIMPLE_DEC_TYPE_MP3;
        if(aac){cfg.dec_cfg=&ac;cfg.cfg_size=sizeof(ac);}
        auto rawtype=aac?ESP_AUDIO_TYPE_AAC:flac?ESP_AUDIO_TYPE_FLAC:ESP_AUDIO_TYPE_MP3;
        if(!esp_audio_dec_get_ops(rawtype)){
            auto r=aac?esp_aac_dec_register():flac?esp_flac_dec_register():esp_mp3_dec_register();
            if(r!=ESP_AUDIO_ERR_OK&&r!=ESP_AUDIO_ERR_ALREADY_EXIST){err="Blad rejestracji dekodera";break;}
            if(r==ESP_AUDIO_ERR_OK)owned=rawtype;
        }
        if(esp_audio_simple_dec_open(&cfg,&dec)!=ESP_AUDIO_ERR_OK||!dec){err="Blad dekodera";break;}
        constexpr size_t CAP=4096, BUFFER=512*1024+1, PREBUFFER=(BUFFER-1)/4;
        size_t oc=32768;
        in=(uint8_t*)heap_caps_malloc(CAP,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);
        out=(uint8_t*)heap_caps_malloc(oc,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);
        storage=(uint8_t*)heap_caps_malloc(BUFFER,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);
        if(!in||!out||!storage){err="Brak PSRAM";break;}
        net.buffer=xStreamBufferCreateStatic(BUFFER,1,storage,&buffer_control);
        if(!net.buffer){err="Blad bufora";break;}
        net.http=h;net.interval=headers.interval;net.ogg=ogg;
        {std::lock_guard<std::mutex>g(lock);current.format=aac?"AAC":ogg?"FLAC/OGG":flac?"FLAC":"MP3";current.bitrate=headers.bitrate;current.buffer_capacity=BUFFER-1;}
        session_start=speed_sample=esp_timer_get_time();
        if(xTaskCreate(network_task,"inet_radio_net",12288,&net,4,nullptr)!=pdPASS){err="Blad zadania sieci";break;}
        net_started=true;
        sample_buffer(true);
        net.last_network=esp_timer_get_time();
        // A live stream must reach 25% before playback (or re-playback).
        // If a server ends early, drain whatever audio actually arrived.
        auto prebuffer=[&](const char* status)->bool{
            state(status);
            size_t previous=xStreamBufferBytesAvailable(net.buffer);
            int64_t progress=esp_timer_get_time();
            while(!stopping&&!net.done&&xStreamBufferBytesAvailable(net.buffer)<PREBUFFER){
                check_pcm_gap();sample_buffer();
                const size_t available=xStreamBufferBytesAvailable(net.buffer);
                const int64_t now=esp_timer_get_time();
                if(available>previous){previous=available;progress=now;}
                if(now-progress>10000000){err="Brak danych - watchdog bufora";return false;}
                vTaskDelay(pdMS_TO_TICKS(20));
            }
            check_pcm_gap();sample_buffer();
            return !stopping;
        };
        if(!prebuffer("Buforowanie do 25%..."))break;
        bool failed=false;
        uint64_t bytes=0,frames=0;
        int64_t last_pcm=esp_timer_get_time(), first_pcm=0;
        while(!stopping&&!failed){
            const auto now=esp_timer_get_time();
            sample_buffer();
            if(now-last_pcm>15000000){err="Brak audio - watchdog";break;}
            size_t n=xStreamBufferReceive(net.buffer,in,CAP,pdMS_TO_TICKS(100));
            if(!n){
                if(net.done)break;
                if(first_pcm){
                    {std::lock_guard<std::mutex>g(lock);++current.buffer_empty_events;}
                    ESP_LOGW(TAG,"Network buffer empty; rebuffering to %u bytes",(unsigned)PREBUFFER);
                }
                check_pcm_gap();sample_buffer();
                if(!prebuffer("Ponowne buforowanie do 25%...")){failed=true;break;}
                // Waiting for network data is not a decoder stall.
                last_pcm=esp_timer_get_time();
                continue;
            }
            bytes+=n;
            esp_audio_simple_dec_raw_t raw{};raw.buffer=in;raw.len=n;
            raw.eos=net.done&&xStreamBufferBytesAvailable(net.buffer)==0;
            unsigned stalled=0;
            while(raw.len&&!stopping){
                if(esp_timer_get_time()-last_pcm>15000000){err="Brak audio - watchdog";failed=true;break;}
                raw.consumed=0;
                esp_audio_simple_dec_out_t f{};f.buffer=out;f.len=oc;
                auto ret=esp_audio_simple_dec_process(dec,&raw,&f);
                if(ret==ESP_AUDIO_ERR_BUFF_NOT_ENOUGH&&f.needed_size>oc&&f.needed_size<=512*1024){
                    auto*p=(uint8_t*)heap_caps_realloc(out,f.needed_size,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);
                    if(!p){err="Brak PSRAM dekodera";failed=true;break;}
                    out=p;oc=f.needed_size;continue;
                }
                if(ret!=ESP_AUDIO_ERR_OK||raw.consumed>raw.len){
                    ESP_LOGE(TAG,"Decoder ret=%d, input=%u",(int)ret,(unsigned)raw.len);
                    err="Blad dekodowania";error_detail="DEC "+std::to_string(static_cast<int>(ret));failed=true;break;
                }
                if(f.decoded_size){
                    esp_audio_simple_dec_info_t i{};
                    if(esp_audio_simple_dec_get_info(dec,&i)!=ESP_AUDIO_ERR_OK||!pcm(out,f.decoded_size,i)){
                        err="Blad PCM/I2S";failed=true;break;
                    }
                    last_pcm=esp_timer_get_time();
                    if(!first_pcm){first_pcm=last_pcm;playback_started=true;}
                    if(last_pcm-first_pcm>=60000000)stable=true;
                    const uint64_t decoded_frames=f.decoded_size/(i.channel*(i.bits_per_sample/8));
                    frames+=decoded_frames;
                    audio_us+=decoded_frames*1000000ULL/i.sample_rate;
                    state("Odtwarzanie strumienia");
                    if(frames>=i.sample_rate*3ULL){
                        std::lock_guard<std::mutex>g(lock);
                        if(!current.bitrate)current.bitrate=bytes*8ULL*i.sample_rate/frames;
                    }
                }
                if(raw.consumed){raw.buffer+=raw.consumed;raw.len-=raw.consumed;stalled=0;}
                else if(!f.decoded_size||++stalled>32){err="Brak postepu dekodera";failed=true;break;}
            }
        }
        if(net.format_error){err="OGG: blad formatu lub ciaglosci";}
        else if(!stopping && !failed && std::strcmp(err,"Koniec transmisji - PLAY")==0){
            const int r=net.read_result.load();
            if(r<0){err="Blad odczytu HTTP";error_detail="READ "+std::to_string(r);}
            else if(r==0){err="Koniec odczytu HTTP";error_detail="READ 0";}
        }
    }while(false);
    check_pcm_gap();
    net.cancel=true;
    // The network task owns the HTTP read calls; never close its handle early.
    while(net_started&&!net.done){vTaskDelay(pdMS_TO_TICKS(20));}
    if(net.format_error && net.ogg_error){err="OGG: blad formatu lub ciaglosci";error_detail=net.ogg_error;}
    if(dec){esp_audio_simple_dec_close(dec);}
    if(h){esp_http_client_close(h);esp_http_client_cleanup(h);}
    if(net.buffer){vStreamBufferDelete(net.buffer);}
    {std::lock_guard<std::mutex>g(lock);
        current.buffer_bytes=0;current.buffer_capacity=0;current.network_sample_valid=false;current.network_kbps=0;
        if(!stopping){current.last_error=err;if(!error_detail.empty())current.last_error+=" ("+error_detail+")";}
    }
    free(storage);free(in);free(out);close_dac();
    if(owned!=ESP_AUDIO_TYPE_UNSUPPORT){esp_audio_dec_unregister(owned);}
    return err;
}
void worker(void*arg){
    std::unique_ptr<std::string> url(static_cast<std::string*>(arg));
    unsigned attempt=0;
    const unsigned delays[]={1,3,5,10,30};
    while(!stopping){
        bool stable=false;
        {std::lock_guard<std::mutex>g(lock);
            auto last=std::move(current.last_error);
            const auto retries=current.reconnects, empty=current.buffer_empty_events, gaps=current.pcm_gaps;
            current=Info{};current.status="Laczenie...";current.url=*url;
            current.last_error=std::move(last);current.reconnects=retries;current.buffer_empty_events=empty;current.pcm_gaps=gaps;
        }
        ESP_LOGI(TAG,"Session attempt %u",attempt+1);
        const char* reason=session(*url,stable,attempt%16);
        if(stopping)break;
        ESP_LOGW(TAG,"Session interrupted: %s",reason);
        {std::lock_guard<std::mutex>g(lock);++current.reconnects;}
        if(stable)attempt=0;
        unsigned wait=delays[std::min<unsigned>(attempt,4)];
        if(attempt<1000000)++attempt;
        for(unsigned tick=0;tick<wait*10&&!stopping;++tick){
            if(tick%10==0){char msg[96];snprintf(msg,sizeof(msg),"Ponowne laczenie za %u s",wait-tick/10);state(msg);}
            vTaskDelay(pdMS_TO_TICKS(100));
        }
    }
    url.reset();state("Zatrzymano");active=false;
    vTaskDelete(nullptr);
}
}
bool start(const std::string&url){
    if(active.exchange(true))return false;
    stopping=false;
    {std::lock_guard<std::mutex>g(lock);current=Info{};current.status="Laczenie...";current.url=url;}
    auto*p=new(std::nothrow)std::string(url);
    if(!p||xTaskCreate(worker,"inet_radio",24576,p,5,nullptr)!=pdPASS){
        delete p;{std::lock_guard<std::mutex>g(lock);current.status="Blad zadania audio";current.last_error=current.status;}active=false;return false;
    }
    return true;
}
void stop(){stopping=true;}
void mute(bool m){muted=m;}
bool running(){return active;}
Info info(){std::lock_guard<std::mutex>g(lock);return current;}
}
