#include "RadioEngine.hpp"
#include "RadioExternalWorker.hpp"
#include "RadioPcmPolicy.hpp"
#include "RadioTlsGuard.hpp"
#include "RadioOggFlac.hpp"
#include "RadioOggProbe.hpp"
#include "sdkconfig.h"
#if defined(CONFIG_AUDIO_SIMPLE_DEC_OGG_SUPPORT) && CONFIG_AUDIO_SIMPLE_DEC_OGG_SUPPORT
#define RADIO_HAS_OGG_SIMPLE 1
#include "impl/esp_vorbis_dec.h"
#include "impl/esp_opus_dec.h"
#else
#define RADIO_HAS_OGG_SIMPLE 0
#endif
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
#include <map>
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <memory>
#include <new>
#include <cctype>
#include <cstdlib>
#include <utility>
#include <cerrno>
namespace radio_engine {
namespace {
constexpr char TAG[]="INET_RADIO";
constexpr int64_t LOG_PERIOD_US=10000000;
// Query strings can contain credentials. Enable only for private diagnostic logs.
constexpr bool LOG_URL_QUERY=false;
std::string log_text(std::string v,size_t limit=400){
    if(v.size()>limit)v.resize(limit);
    for(char &c:v)if(static_cast<unsigned char>(c)<32 || c==127)c=' ';
    return v;
}
std::string log_url(const std::string& u){
    auto v=u;
    const auto scheme=v.find("://");
    const auto start=scheme==std::string::npos?0:scheme+3;
    const auto end=v.find_first_of("/?#",start);
    const auto at=v.find('@',start);
    if(at!=std::string::npos && (end==std::string::npos||at<end))v.replace(start,at-start,"[hidden]");
    if(!LOG_URL_QUERY){auto q=v.find_first_of("?#");if(q!=std::string::npos)v.replace(q,std::string::npos,"?[hidden]");}
    return log_text(v,2048);
}
std::atomic<bool> active{false}, stopping{false}, muted{false};
#if RADIO_EXTERNAL_STACKS
radio_external::Worker decoder_slot, network_slot;
// Written only after acquiring active; read by its exclusive session worker.
bool external_session=false;
#endif
void engine_mem(const char* stage){
    const auto dma=MALLOC_CAP_INTERNAL|MALLOC_CAP_DMA;
    ESP_LOGI(TAG,"[ENGINE MEM] %s DMA=%u largest=%u PSRAM=%u",stage,
        (unsigned)heap_caps_get_free_size(dma),(unsigned)heap_caps_get_largest_free_block(dma),
        (unsigned)heap_caps_get_free_size(MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT));
}
std::mutex lock; Info current;
void state(const char *msg){std::lock_guard<std::mutex>g(lock);current.status=msg;}
// V0.2c: decoder produces PCM16 into a PSRAM SPSC stream buffer.
// A separate task is the sole writer to I2S and owns the volume ramp.
constexpr size_t DMA_DESCRIPTORS=8, DMA_FRAMES=256;
constexpr size_t PCM_TASK_STACK=4096;
i2s_chan_handle_t tx=nullptr;
bool enabled=false; // written by output task; read by owner only after join
uint32_t rate=0;     // immutable while the output task is running
int gain=0;
StreamBufferHandle_t pcm_queue=nullptr;
StreamBufferHandle_t live_net_queue=nullptr; // protected by lock; snapshot only
StaticStreamBuffer_t pcm_control{}, network_control{}; // internal BSS, exclusive engine session
uint8_t* pcm_storage=nullptr;
std::atomic<bool> pcm_cancel{false}, pcm_drain{false}, pcm_done{true};
std::atomic<bool> pcm_failed{false}, pcm_started{false};
int64_t last_pcm_write=0;
bool gap_reported=false;

// Only the I2S task invokes this detector. The estimate is a conservative
// upper bound, not an actual DMA underrun interrupt counter.
void check_pcm_gap(){
    if(stopping||pcm_cancel||pcm_drain||!enabled||!rate||!last_pcm_write||gap_reported)return;
    const int64_t limit=(DMA_DESCRIPTORS*DMA_FRAMES+128)*1000000LL/rate+2000;
    const int64_t gap=esp_timer_get_time()-last_pcm_write;
    if(gap>limit){
        gap_reported=true;
        {std::lock_guard<std::mutex>g(lock);++current.pcm_gaps;}
        ESP_LOGW(TAG,"PCM supply gap: %lld us (DMA reserve bound %lld us)",(long long)gap,(long long)limit);
    }
}
void pcm_written(){last_pcm_write=esp_timer_get_time();gap_reported=false;}
uint32_t pcm_reserve_ms(){
    return pcm_queue?radio_pcm_policy::duration_ms(xStreamBufferBytesAvailable(pcm_queue),rate):0U;
}
void pcm_output_task(void*){
    const size_t start_target=radio_pcm_policy::bytes_for_ms(rate,radio_pcm_policy::start_ms);
    int16_t out[256];
    while(!stopping&&!pcm_cancel){
        const size_t available=xStreamBufferBytesAvailable(pcm_queue);
        if(pcm_drain&&available==0)break;
        if(!enabled){
            if(available<start_target&&!pcm_drain){vTaskDelay(1);continue;}
            if(i2s_channel_enable(tx)!=ESP_OK){pcm_failed=true;break;}
            enabled=true;
        }
        const size_t n=xStreamBufferReceive(pcm_queue,out,sizeof(out),pdMS_TO_TICKS(20));
        if(!n){check_pcm_gap();continue;}
        if(n%radio_pcm_policy::frame_bytes){pcm_failed=true;break;}
        const int vol=muted?0:std::max(0,std::min(100,board_codec_volume_get()));
        const int target=vol*vol*65536/10000;
        for(size_t f=0;f<n/4;++f){
            if(!vol)gain=0;
            else if(gain<target)gain=std::min(target,gain+256);
            else if(gain>target)gain=std::max(target,gain-256);
            for(size_t ch=0;ch<2;++ch){
                const size_t pos=f*2+ch;
                out[pos]=static_cast<int16_t>(int64_t(out[pos])*gain/65536LL);
            }
        }
        size_t sent=0;
        while(sent<n&&!stopping&&!pcm_cancel){
            size_t done=0;
            check_pcm_gap();
            const auto result=i2s_channel_write(tx,reinterpret_cast<uint8_t*>(out)+sent,n-sent,&done,1000);
            if(done){
                pcm_written();sent+=done;
                if(!pcm_started.exchange(true))ESP_LOGI(TAG,"[PCM OUT] started: %u Hz, initial target=%u ms",(unsigned)rate,radio_pcm_policy::start_ms);
            }
            if(result!=ESP_OK||!done){
                check_pcm_gap();
                if(!stopping&&!pcm_cancel)pcm_failed=true;
                break;
            }
        }
        if(pcm_failed)break;
    }
    // On a deliberate rate change or clean end, allow the last DMA frames to
    // leave the peripheral. Stop/station changes remain cancellable.
    if(enabled&&pcm_drain&&!pcm_cancel&&!stopping&&!pcm_failed&&rate){
        const int64_t until=esp_timer_get_time()+int64_t(DMA_DESCRIPTORS*DMA_FRAMES)*1000000LL/rate+10000;
        while(!stopping&&!pcm_cancel&&esp_timer_get_time()<until)vTaskDelay(1);
    }
    ESP_LOGI(TAG,"[PCM OUT] exit failed=%d stack free=%u B",int(pcm_failed.load()),(unsigned)uxTaskGetStackHighWaterMark(nullptr));
    pcm_started=false;
    // No queue/driver/global accesses after publishing completion.
    pcm_done=true;
    vTaskDelete(nullptr);
}
void close_dac(bool drain=false){
    if(drain&&!stopping&&!pcm_failed)pcm_drain=true;
    else pcm_cancel=true;
    while(!pcm_done)vTaskDelay(1);
    if(tx){
        if(enabled)i2s_channel_disable(tx);
        i2s_del_channel(tx);tx=nullptr;
        for(auto p:{GPIO_NUM_2,GPIO_NUM_3,GPIO_NUM_4})gpio_reset_pin(p);
    }
    // The info() reader is serialized with removal of the queue handle.
    StreamBufferHandle_t old_queue=nullptr;
    {
        std::lock_guard<std::mutex>g(lock);
        old_queue=pcm_queue;pcm_queue=nullptr;
        current.pcm_buffer_bytes=0;current.pcm_buffer_capacity=0;current.pcm_buffer_ms=0;
        current.pcm_output_ready=false;
    }
    if(old_queue)vStreamBufferDelete(old_queue);
    free(pcm_storage);pcm_storage=nullptr;
    enabled=false;rate=0;gain=0;last_pcm_write=0;gap_reported=false;
    pcm_started=false;pcm_failed=false;pcm_cancel=false;pcm_drain=false;
}
bool open_dac(uint32_t hz){
    close_dac(true);
    if(stopping)return false;
    pcm_storage=static_cast<uint8_t*>(heap_caps_malloc(radio_pcm_policy::capacity+1,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT));
    if(!pcm_storage)return false;
    auto queue=xStreamBufferCreateStatic(radio_pcm_policy::capacity+1,1,pcm_storage,&pcm_control);
    if(!queue){close_dac();return false;}
    {
        std::lock_guard<std::mutex>g(lock);
        pcm_queue=queue;current.pcm_buffer_capacity=radio_pcm_policy::capacity;
    }
    for(auto p:{GPIO_NUM_2,GPIO_NUM_3,GPIO_NUM_4}){rtc_gpio_hold_dis(p);rtc_gpio_deinit(p);gpio_hold_dis(p);gpio_reset_pin(p);gpio_sleep_sel_dis(p);}
    i2s_chan_config_t c=I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_0,I2S_ROLE_MASTER);
    c.dma_desc_num=DMA_DESCRIPTORS;c.dma_frame_num=DMA_FRAMES;c.auto_clear=true;
    engine_mem("before I2S DMA allocation");
    if(i2s_new_channel(&c,&tx,nullptr)!=ESP_OK){close_dac();return false;}
    i2s_std_config_t cfg{};cfg.clk_cfg=I2S_STD_CLK_DEFAULT_CONFIG(hz);cfg.clk_cfg.mclk_multiple=I2S_MCLK_MULTIPLE_256;
    cfg.slot_cfg=I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_16BIT,I2S_SLOT_MODE_STEREO);
    cfg.gpio_cfg.mclk=I2S_GPIO_UNUSED;cfg.gpio_cfg.bclk=GPIO_NUM_2;cfg.gpio_cfg.ws=GPIO_NUM_3;cfg.gpio_cfg.dout=GPIO_NUM_4;cfg.gpio_cfg.din=I2S_GPIO_UNUSED;
    if(i2s_channel_init_std_mode(tx,&cfg)!=ESP_OK){close_dac();return false;}
    for(auto p:{GPIO_NUM_2,GPIO_NUM_3,GPIO_NUM_4}){gpio_set_drive_capability(p,GPIO_DRIVE_CAP_3);gpio_sleep_sel_dis(p);}
    rate=hz;pcm_done=false;
    engine_mem("before PCM task");
    if(xTaskCreate(pcm_output_task,"inet_radio_i2s",PCM_TASK_STACK,nullptr,7,nullptr)!=pdPASS){
        pcm_done=true;close_dac();return false;
    }
    engine_mem("PCM task created");
    ESP_LOGI(TAG,"[PCM BUFFER] capacity=%u KiB start=%u ms high=%u ms DMA=%ux%u I2S0 stereo 16-bit %u Hz GPIO2/3/4",
        (unsigned)(radio_pcm_policy::capacity/1024),radio_pcm_policy::start_ms,radio_pcm_policy::high_ms,
        (unsigned)DMA_DESCRIPTORS,(unsigned)DMA_FRAMES,(unsigned)hz);
    return true;
}
bool pcm(const uint8_t* p,size_t n,const esp_audio_simple_dec_info_t&i){
    if(!i.sample_rate||i.sample_rate>192000||i.channel<1||i.channel>2||(i.bits_per_sample!=16&&i.bits_per_sample!=24&&i.bits_per_sample!=32))return false;
    const size_t b=i.bits_per_sample/8,frame=b*i.channel;
    if(n%frame||pcm_failed)return false;
    if(!tx||rate!=i.sample_rate){if(!open_dac(i.sample_rate))return false;}
    const size_t high=radio_pcm_policy::bytes_for_ms(rate,radio_pcm_policy::high_ms);
    if(high<radio_pcm_policy::frame_bytes)return false;
    {std::lock_guard<std::mutex>g(lock);current.rate=i.sample_rate;current.bits=i.bits_per_sample;}
    int16_t out[256];
    while(n&&!stopping&&!pcm_failed){
        const size_t frames=std::min<size_t>(128,n/frame);
        for(size_t f=0;f<frames;++f){
            for(size_t ch=0;ch<2;++ch){
                const auto* src=p+f*frame+(i.channel==1?0:ch)*b;
                int32_t v=0;
                if(b==2){int16_t x;memcpy(&x,src,2);v=int32_t(x)*65536;}
                else if(b==3){uint32_t x=uint32_t(src[0])<<8|uint32_t(src[1])<<16|uint32_t(src[2])<<24;memcpy(&v,&x,4);}
                else memcpy(&v,src,4);
                out[f*2+ch]=static_cast<int16_t>(v/65536);
            }
        }
        size_t sent=0;const size_t len=frames*4;
        while(sent<len&&!stopping&&!pcm_failed){
            const size_t pending=xStreamBufferBytesAvailable(pcm_queue);
            if(pending>=high){vTaskDelay(1);continue;}
            const size_t room=high-pending;
            const size_t wanted=(len-sent<room?len-sent:room)&~size_t(3);
            if(!wanted){vTaskDelay(1);continue;}
            const size_t done=xStreamBufferSend(pcm_queue,reinterpret_cast<uint8_t*>(out)+sent,wanted,pdMS_TO_TICKS(20));
            if(done%4){pcm_failed=true;return false;}
            sent+=done;
        }
        if(stopping||pcm_failed)return false;
        p+=frames*frame;n-=frames*frame;
    }
    return !stopping&&!pcm_failed;
}
struct Headers {std::string type;int interval=0;unsigned bitrate=0;std::string location,name,genre,description,station_url,server,connection,content_length,transfer_encoding,audio_info;};
esp_err_t event(esp_http_client_event_t*e){if(e->event_id==HTTP_EVENT_ON_HEADER&&e->header_key&&e->header_value){auto*h=static_cast<Headers*>(e->user_data);std::string k=e->header_key;std::transform(k.begin(),k.end(),k.begin(),[](unsigned char c){return std::tolower(c);});if(k=="location")h->location=e->header_value;else if(k=="content-type")h->type=e->header_value;else if(k=="icy-metaint")h->interval=atoi(e->header_value);else if(k=="icy-br")h->bitrate=atoi(e->header_value)*1000U;
else if(k=="icy-name")h->name=e->header_value;else if(k=="icy-genre")h->genre=e->header_value;
else if(k=="icy-description")h->description=e->header_value;else if(k=="icy-url")h->station_url=e->header_value;
else if(k=="server")h->server=e->header_value;else if(k=="connection")h->connection=e->header_value;
else if(k=="content-length")h->content_length=e->header_value;else if(k=="transfer-encoding")h->transfer_encoding=e->header_value;
else if(k=="ice-audio-info"||k=="icy-audio-info")h->audio_info=e->header_value;}return ESP_OK;}
// Split only when ARTIST is absent; leave real separate fields untouched.
void split_combined_metadata(std::string& artist,std::string& title){
    auto trim_meta=[](const std::string& value)->std::string{
        const auto first=value.find_first_not_of(" \t\r\n");
        if(first==std::string::npos)return {};
        return value.substr(first,value.find_last_not_of(" \t\r\n")-first+1);
    };
    if(!trim_meta(artist).empty())return;
    size_t best=std::string::npos,length=0;
    for(const char* separator:{" - "," \xE2\x80\x93 "," \xE2\x80\x94 "," / "}){
        const auto pos=title.find(separator);
        if(pos<best){best=pos;length=strlen(separator);}
    }
    if(best==std::string::npos)return;
    auto a=trim_meta(title.substr(0,best));
    auto t=trim_meta(title.substr(best+length));
    if(a.empty()||t.empty())return;
    artist=std::move(a);title=std::move(t);
}
// FM HIT 90.3 supplies TITLE YYYY ARTIST, without an ARTIST tag.
// Enable only for the known station; reject multiple plausible year tokens.
bool split_hit_year(std::string& artist,std::string& title){
    if(!artist.empty())return false;
    size_t found=std::string::npos;
    for(size_t p=1;p+5<title.size();++p){
        if(title[p-1]!=' '||title[p+4]!=' ')continue;
        unsigned year=0;bool digits=true;
        for(size_t j=0;j<4;++j){const char c=title[p+j];if(c<'0'||c>'9'){digits=false;break;}year=year*10U+unsigned(c-'0');}
        if(!digits||year<1900||year>2099)continue;
        if(found!=std::string::npos)return false;
        found=p;
    }
    if(found==std::string::npos)return false;
    const size_t title_end=title.find_last_not_of(' ',found-1);
    const size_t artist_start=title.find_first_not_of(' ',found+4);
    if(title_end==std::string::npos||artist_start==std::string::npos)return false;
    auto a=title.substr(artist_start);auto t=title.substr(0,title_end+1);
    if(a.empty()||t.empty())return false;
    artist=std::move(a);title=std::move(t);return true;
}
void metadata(const std::string &block) {
    std::string artist, title;
    if (!radio_parse::icy_title(block, artist, title)) return;
    split_combined_metadata(artist,title);
    bool hit_station=false;
    {std::lock_guard<std::mutex>g(lock);hit_station=current.icy_name=="FM HIT 90.3";}
    if(hit_station&&split_hit_year(artist,title))ESP_LOGI(TAG,"[META YEAR] split TITLE YYYY ARTIST");
    bool changed=false;
    {std::lock_guard<std::mutex> guard(lock);
     changed=current.artist!=artist||current.title!=title;
     current.artist=artist;current.title=title;}
    if(changed)ESP_LOGI(TAG,"[TRACK] artist=%s | title=%s",log_text(artist).c_str(),log_text(title).c_str());
}
struct Network {
    esp_http_client_handle_t http=nullptr;
    StreamBufferHandle_t buffer=nullptr;
    int interval=0;
    bool ogg=false;
    bool simple_ogg=false;
    std::string prefix;
    std::atomic<bool> cancel{false}, done{false}, format_error{false};
    std::atomic<int64_t> last_network{0};
    std::atomic<uint64_t> received_bytes{0};
    // INT_MAX is the sentinel for no failed read yet; zero denotes end/no data.
    std::atomic<int> read_result{2147483647};
    int read_errno=0; bool body_complete=false;
    // Native FLAC byte offset, published before writing the new STREAMINFO.
    // Only one outstanding boundary; producer waits only at a second boundary.
    static constexpr uint64_t NO_CHAIN=UINT64_MAX;
    std::atomic<uint64_t> boundary{NO_CHAIN};
    uint64_t emitted=0; // producer only
    uint32_t chains=0; // consumer only
    uint32_t producer_chain=0; // producer only
    std::mutex tags_lock;
    struct Track { std::string artist,title; };
    std::map<uint32_t,Track> tracks;

    const char* ogg_error=nullptr; // static string from demux, read only after done
};
bool cancelled(const Network& net){return stopping||net.cancel;}
void read_end(Network& net,int n,int saved_errno){
    if(cancelled(net))return;
    net.read_result=n;net.read_errno=saved_errno;
    net.body_complete=esp_http_client_is_complete_data_received(net.http);
    ESP_LOGW(TAG,"[READ END] ret=%d errno=%d (%s) complete=%d RX=%llu B",n,saved_errno,strerror(saved_errno),int(net.body_complete),(unsigned long long)net.received_bytes.load());
}
bool read_exact(Network& net,char* p,int n){
    while(n&&!cancelled(net)){
        errno=0;int k=esp_http_client_read(net.http,p,n);
        if(k<=0){read_end(net,k,errno);return false;}
        net.received_bytes.fetch_add(static_cast<uint64_t>(k),std::memory_order_relaxed);
        net.last_network=esp_timer_get_time();p+=k;n-=k;
    }
    return n==0;
}
void network_run(Network& net){
    uint8_t chunk[4096];
    int left=net.interval;
    RadioOggFlac demux;
    radio_ogg::Comments ogg_comments;
    auto observe=[&](const uint8_t* p,size_t n){
        if(!net.simple_ogg)return;
        ogg_comments.feed(p,n,[](const std::string& a,const std::string& t){
            auto artist=log_text(a),title=log_text(t);
            split_combined_metadata(artist,title);
            {std::lock_guard<std::mutex> g(lock);current.artist=artist;current.title=title;}
            ESP_LOGI(TAG,"[OGG TAG] artist=%s | title=%s",artist.c_str(),title.c_str());
        });
    };
    auto sink=[&](const uint8_t* p,size_t n){
        size_t sent=0;
        while(sent<n&&!cancelled(net)){
            const size_t k=xStreamBufferSend(net.buffer,p+sent,n-sent,pdMS_TO_TICKS(50));
            sent+=k;net.emitted+=k;
        }
        return sent==n;
    };
    auto chain=[&](uint32_t old_serial,uint32_t old_seq,uint32_t new_serial){
        ESP_LOGI(TAG,"[OGG EOS] serial=%08lx seq=%lu",(unsigned long)old_serial,(unsigned long)old_seq);
        while(net.boundary.load()!=Network::NO_CHAIN&&!cancelled(net))vTaskDelay(pdMS_TO_TICKS(10));
        if(cancelled(net))return false;
        ESP_LOGI(TAG,"[OGG BOS] serial=%08lx offset=%llu",(unsigned long)new_serial,(unsigned long long)net.emitted);
        ++net.producer_chain;
        net.boundary.store(net.emitted);
        return true;
    };
    auto comments=[&](uint32_t serial,const uint8_t* p,size_t n){
        if(n<4)return;
        const size_t declared=(size_t(p[1])<<16)|(size_t(p[2])<<8)|p[3];
        if(declared!=n-4)return;
        p+=4;n-=4;
        auto number=[&](uint32_t& v){
            if(n<4)return false;
            v=uint32_t(p[0])|(uint32_t(p[1])<<8)|(uint32_t(p[2])<<16)|(uint32_t(p[3])<<24);
            p+=4;n-=4;return true;
        };
        uint32_t vendor=0,count=0;
        if(!number(vendor)||vendor>n)return;
        p+=vendor;n-=vendor;
        if(!number(count)||count>n/4)return;
        unsigned logged=0;
        Network::Track track;
        for(uint32_t j=0;j<count;++j){
            uint32_t len=0;if(!number(len)||len>n)return;
            std::string tag(reinterpret_cast<const char*>(p),len);
            const auto eq=tag.find('=');
            const auto key=radio_playlist::lower(tag.substr(0,eq));
            if(eq!=std::string::npos){
                if(key=="artist")track.artist=log_text(tag.substr(eq+1));
                if(key=="title")track.title=log_text(tag.substr(eq+1));
            }
            if(eq!=std::string::npos&&logged<8&&
               (key=="artist"||key=="title"||key=="album"||key=="genre"||key=="description"||key=="organization")){
                ESP_LOGI(TAG,"[FLAC TAG] serial=%08lx %s",(unsigned long)serial,log_text(tag).c_str());++logged;
            }
            p+=len;n-=len;
        }
        {
            std::lock_guard<std::mutex> guard(net.tags_lock);
            auto &t=net.tracks[net.producer_chain];
            if(!track.artist.empty())t.artist=std::move(track.artist);
            if(!track.title.empty())t.title=std::move(track.title);
        }
        if(!logged)ESP_LOGI(TAG,"[FLAC TAG] serial=%08lx no artist/title tags in comment block",(unsigned long)serial);
    };
    if(!net.prefix.empty()){
        const auto* p=reinterpret_cast<const uint8_t*>(net.prefix.data());
        observe(p,net.prefix.size());
        bool ok=net.ogg?demux.feed(p,net.prefix.size(),sink,chain,comments):sink(p,net.prefix.size());
        if(!ok){net.ogg_error=demux.error();net.format_error=!cancelled(net);return;}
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
        errno=0;int n=esp_http_client_read(net.http,reinterpret_cast<char*>(chunk),want);
        if(n<=0){read_end(net,n,errno);break;}
        net.received_bytes.fetch_add(static_cast<uint64_t>(n),std::memory_order_relaxed);
        net.last_network=esp_timer_get_time();
        if(net.interval>0)left-=n;
        observe(chunk,static_cast<size_t>(n));
        if(net.ogg){
            if(!demux.feed(chunk,static_cast<size_t>(n),sink,chain,comments)){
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
}
void network_job(void* arg){
    auto& net=*static_cast<Network*>(arg);
    network_run(net); // destroy demux comment storage before signalling completion
    ESP_LOGI(TAG,"[NET STACK] high water mark=%u B",(unsigned)uxTaskGetStackHighWaterMark(nullptr));
    net.done=true; // no further access to net after publishing completion
}
void network_task(void* arg){network_job(arg);vTaskDelete(nullptr);}
const char* session(const std::string& url, bool& stable, unsigned candidate_skip, unsigned& underruns){
    esp_http_client_handle_t h=nullptr;
    esp_audio_simple_dec_handle_t dec=nullptr;
    esp_audio_type_t owned=ESP_AUDIO_TYPE_UNSUPPORT;
    uint8_t *in=nullptr,*out=nullptr,*storage=nullptr;
    const char* err="Koniec transmisji - PLAY";
    Headers headers;
    Network net;
    bool net_started=false;
    std::string error_detail;
    int64_t last_sample=0, last_log=0;
    uint32_t decoder_bitrate=0; uint64_t consumed_bytes=0, br_bytes=0, br_audio=0;
    int64_t session_start=0, speed_sample=0;
    uint64_t speed_bytes=0, audio_us=0, fill_sum=0, fill_samples=0, pcm_sum=0, pcm_samples=0;
    uint32_t pcm_min=0;
    uint32_t fill_min=100;
    bool playback_started=false;
    auto sample_buffer=[&](bool force=false){
        const int64_t now=esp_timer_get_time();
        if(!force && now-last_sample<250000)return;
        last_sample=now;
        const auto available=static_cast<uint32_t>(xStreamBufferBytesAvailable(net.buffer));
        Info report; bool emit=false;
        {std::lock_guard<std::mutex>g(lock);
        current.buffer_bytes=available;
        current.pcm_buffer_bytes=pcm_queue?static_cast<uint32_t>(xStreamBufferBytesAvailable(pcm_queue)):0U;
        current.pcm_buffer_ms=radio_pcm_policy::duration_ms(current.pcm_buffer_bytes,rate);
        current.pcm_output_ready=pcm_started.load();
        if(current.pcm_output_ready){
            const uint32_t value=current.pcm_buffer_ms;
            if(!pcm_samples||value<pcm_min)pcm_min=value;
            pcm_sum+=value;++pcm_samples;
            current.pcm_stats_valid=true;
            current.pcm_buffer_min_ms=pcm_min;
            current.pcm_buffer_avg_ms=static_cast<uint32_t>(pcm_sum/pcm_samples);
        }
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
        if(now-last_log>=LOG_PERIOD_US){last_log=now;report=current;emit=true;}
        }
        if(emit)ESP_LOGI(TAG,"[STATS] session=%us audio=%us RX=%u kb/s total=%llu KiB BUF=%u/%u KiB min/avg=%u/%u%% BR=%u kb/s R=%u P=%u PCM=%u CHAIN=%u",
            (unsigned)report.session_seconds,(unsigned)report.audio_seconds,(unsigned)report.network_kbps,(unsigned long long)(net.received_bytes.load()/1024),
            (unsigned)(report.buffer_bytes/1024),(unsigned)(report.buffer_capacity/1024),(unsigned)report.buffer_min_percent,(unsigned)report.buffer_avg_percent,(unsigned)(report.bitrate/1000),(unsigned)report.reconnects,(unsigned)report.buffer_empty_events,(unsigned)report.pcm_gaps,(unsigned)net.chains);
        if(emit){
            ESP_LOGI(TAG,"[PCM BUFFER] queued=%u/%u KiB reserve=%u ms min/avg=%u/%u ms output=%d",
                (unsigned)(report.pcm_buffer_bytes/1024),(unsigned)(report.pcm_buffer_capacity/1024),
                (unsigned)report.pcm_buffer_ms,(unsigned)report.pcm_buffer_min_ms,(unsigned)report.pcm_buffer_avg_ms,int(report.pcm_output_ready));
            const auto ram=MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT;
            const auto dma=MALLOC_CAP_INTERNAL|MALLOC_CAP_DMA;
            ESP_LOGI(TAG,"[MEM] %s internal=%u largest=%u DMA=%u largest=%u PSRAM=%u",radio_tls_guard::mode(),
                (unsigned)heap_caps_get_free_size(ram),(unsigned)heap_caps_get_largest_free_block(ram),
                (unsigned)heap_caps_get_free_size(dma),(unsigned)heap_caps_get_largest_free_block(dma),
                (unsigned)heap_caps_get_free_size(MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT));
        }
    };
    do {
        if(openfm_engine::is_running()||sd_engine::running()){err="I2S0 zajete";break;}
        bool ogg=false,aac=false,mp3=false,flac=false,simple_ogg=false;
        bool opus=false;
        bool unsupported_ogg=false;
        const char* codec_name="MP3";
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
                ESP_LOGI(TAG,"[CONNECT] hop=%d depth=%u URL=%s",r+1,item.second,log_url(address).c_str());
                const int64_t connect_start=esp_timer_get_time();
                h=esp_http_client_init(&c);
                if(!h){err="Blad HTTP";break;}
                esp_http_client_set_header(h,"Icy-MetaData","1");
                esp_http_client_set_header(h,"Accept-Encoding","identity");
                engine_mem("before audio HTTP open");
                auto result=esp_http_client_open(h,0);
                engine_mem("after audio HTTP open");
                if(result!=ESP_OK){ESP_LOGW(TAG,"HTTP open error: %s",esp_err_to_name(result));err="Blad polaczenia z serwerem";error_detail=esp_err_to_name(result);break;}
                const auto header_length=esp_http_client_fetch_headers(h);
                engine_mem("after audio HTTP headers");
                int status=esp_http_client_get_status_code(h);
                {std::lock_guard<std::mutex>g(lock);current.http_status=status;}
                if(status!=200)error_detail="HTTP "+std::to_string(status);
                ESP_LOGI(TAG,"[HTTP] status=%d type=%s headers_result=%lld time=%lld ms",status,log_text(headers.type).c_str(),(long long)header_length,(long long)((esp_timer_get_time()-connect_start)/1000));
                ESP_LOGI(TAG,"[HEADERS] length=%s transfer=%s connection=%s server=%s",log_text(headers.content_length).c_str(),log_text(headers.transfer_encoding).c_str(),log_text(headers.connection).c_str(),log_text(headers.server).c_str());
                if(header_length<0){err="Blad naglowkow HTTP";error_detail="HEADERS "+std::to_string(header_length);break;}
                if(!headers.name.empty()||headers.interval||headers.bitrate)ESP_LOGI(TAG,"[ICY] name=%s genre=%s br=%u kb/s metaint=%d",log_text(headers.name).c_str(),log_text(headers.genre).c_str(),headers.bitrate/1000,headers.interval);
                if(!headers.description.empty()||!headers.station_url.empty()||!headers.audio_info.empty())ESP_LOGI(TAG,"[ICY INFO] description=%s website=%s audio=%s",log_text(headers.description).c_str(),log_url(headers.station_url).c_str(),log_text(headers.audio_info).c_str());
                if(status==301||status==302||status==303||status==307||status==308){
                    auto target=radio_playlist::resolve(address,radio_playlist::trim(headers.location));
                    if(!radio_playlist::http(target)||target.size()>2048||target.find_first_of(" \t\r\n")!=std::string::npos||target==address){err="Blad przekierowania";break;}
                    ESP_LOGI(TAG,"[REDIRECT] %d -> %s",status,log_url(target).c_str());
                    address=std::move(target);continue;
                }
                connected=status==200;
                if(!connected)err=status==403?"HTTP 403 - odmowa dostepu":"Blad odpowiedzi HTTP";
                break;
            }
            if(!connected){ESP_LOGW(TAG,"[CANDIDATE FAILED] %s | %s",err,error_detail.c_str());continue;}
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
            if(!aac&&!mp3&&!flac){err="Format strumienia nieobslugiwany";ESP_LOGW(TAG,"[FORMAT] unsupported MIME=%s prefix=%u B URL=%s",log_text(type).c_str(),(unsigned)net.prefix.size(),log_url(address).c_str());continue;}
            if(ogg){
                // Read only enough of BOS to identify the codec. Replay every byte.
                auto kind=radio_ogg::probe(net.prefix);
                while(kind==radio_ogg::Codec::NeedMore&&!stopping&&net.prefix.size()<282+8){
                    char b[290];size_t want=sizeof(b)-net.prefix.size();
                    if(headers.interval>0){
                        if(net.prefix.size()>=static_cast<size_t>(headers.interval))break;
                        want=std::min(want,static_cast<size_t>(headers.interval)-net.prefix.size());
                    }
                    int n=esp_http_client_read(h,b,static_cast<int>(want));
                    if(n<=0)break;
                    net.prefix.append(b,n);kind=radio_ogg::probe(net.prefix);
                }
                if(kind==radio_ogg::Codec::NeedMore||kind==radio_ogg::Codec::Invalid){err="Blad naglowka OGG";continue;}
                simple_ogg=kind==radio_ogg::Codec::Vorbis||kind==radio_ogg::Codec::Opus;
                opus=kind==radio_ogg::Codec::Opus;
                if(kind!=radio_ogg::Codec::Flac&&!simple_ogg){unsupported_ogg=true;err="Nieobslugiwany kodek OGG";continue;}
                codec_name=simple_ogg?(opus?"OPUS/OGG":"VORBIS/OGG"):"FLAC/OGG";
                ESP_LOGI(TAG,"[OGG PROBE] codec=%s prefix=%u B",codec_name,(unsigned)net.prefix.size());
#if !RADIO_HAS_OGG_SIMPLE
                if(simple_ogg){unsupported_ogg=true;err="OGG: wymagany esp_audio_codec >= 2.5.0 i OGG support";continue;}
#endif
                ogg=!simple_ogg;flac=ogg;
            }else{simple_ogg=false;codec_name=aac?"AAC":flac?"FLAC":"MP3";}
            if(candidate_skip && item.second>0 && !pending.empty()){--candidate_skip;continue;}
            ESP_LOGI(TAG,"[STREAM] active URL=%s codec=%s",log_url(address).c_str(),codec_name);
            selected=true;error_detail.clear();break;
        }
        if(!selected||stopping){if(!stopping&&unsupported_ogg)err="Nieobslugiwany kodek OGG lub brak obslugi w bibliotece";break;}
        err="Koniec transmisji - PLAY";
        esp_audio_simple_dec_cfg_t cfg{};
        esp_aac_dec_cfg_t ac=ESP_AAC_DEC_CONFIG_DEFAULT();ac.aac_plus_enable=true;
        cfg.dec_type=aac?ESP_AUDIO_SIMPLE_DEC_TYPE_AAC:flac?ESP_AUDIO_SIMPLE_DEC_TYPE_FLAC:ESP_AUDIO_SIMPLE_DEC_TYPE_MP3;
        if(aac){cfg.dec_cfg=&ac;cfg.cfg_size=sizeof(ac);}
        auto rawtype=aac?ESP_AUDIO_TYPE_AAC:flac?ESP_AUDIO_TYPE_FLAC:ESP_AUDIO_TYPE_MP3;
        #if RADIO_HAS_OGG_SIMPLE
        if(simple_ogg){
            cfg.dec_type=ESP_AUDIO_SIMPLE_DEC_TYPE_OGG;
            rawtype=opus?ESP_AUDIO_TYPE_OPUS:ESP_AUDIO_TYPE_VORBIS;
            if(!esp_audio_dec_get_ops(rawtype)){
                auto r=opus?esp_opus_dec_register():esp_vorbis_dec_register();
                if(r!=ESP_AUDIO_ERR_OK&&r!=ESP_AUDIO_ERR_ALREADY_EXIST){err="Blad rejestracji OGG";break;}
                if(r==ESP_AUDIO_ERR_OK)owned=rawtype;
            }
            // Register container parsers only if not already available. Do not
            // unregister global defaults owned by other Brookesia applications.
            if(esp_audio_simple_check_audio_type(cfg.dec_type)!=ESP_AUDIO_ERR_OK){
                esp_audio_simple_dec_register_default();
            }
            if(esp_audio_simple_check_audio_type(cfg.dec_type)!=ESP_AUDIO_ERR_OK){err="Nieobslugiwany kodek OGG lub brak obslugi w bibliotece";break;}
        }else
#endif
        if(!esp_audio_dec_get_ops(rawtype)){
            auto r=aac?esp_aac_dec_register():flac?esp_flac_dec_register():esp_mp3_dec_register();
            if(r!=ESP_AUDIO_ERR_OK&&r!=ESP_AUDIO_ERR_ALREADY_EXIST){err="Blad rejestracji dekodera";break;}
            if(r==ESP_AUDIO_ERR_OK)owned=rawtype;
        }
        engine_mem("before decoder open");
        const auto dec_open=esp_audio_simple_dec_open(&cfg,&dec);
        engine_mem("after decoder open");
        if(dec_open!=ESP_AUDIO_ERR_OK||!dec){err="Blad dekodera";error_detail="OPEN DEC "+std::to_string((int)dec_open);break;}
        constexpr size_t CAP=4096, BUFFER=512*1024+1;
        const unsigned lossy_targets[]={10,15,25,50};
        const unsigned flac_targets[]={25,35,50,50};
        auto target_percent = [&]() -> unsigned {
            const unsigned index = (underruns > 3U) ? 3U : underruns;
            if (flac && !simple_ogg) {
                return flac_targets[index];
            }
            return lossy_targets[index];
        };
        auto target_bytes=[&](){return ((BUFFER-1)*target_percent()+99)/100;};
        size_t oc=32768;
        in=(uint8_t*)heap_caps_malloc(CAP,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);
        out=(uint8_t*)heap_caps_malloc(oc,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);
        storage=(uint8_t*)heap_caps_malloc(BUFFER,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);
        if(!in||!out||!storage){err="Brak PSRAM";break;}
        net.buffer=xStreamBufferCreateStatic(BUFFER,1,storage,&network_control);
        if(!net.buffer){err="Blad bufora";break;}
        net.http=h;net.interval=headers.interval;net.ogg=ogg;net.simple_ogg=simple_ogg;
        net.received_bytes=net.prefix.size();
        {std::lock_guard<std::mutex>g(lock);current.format=codec_name;current.icy_name=headers.name;current.icy_description=headers.description;current.bitrate=0;current.declared_bitrate=headers.bitrate;current.buffer_capacity=BUFFER-1;current.prebuffer_percent=target_percent();current.prebuffer_initial_percent=(flac&&!simple_ogg)?flac_targets[0]:lossy_targets[0];live_net_queue=net.buffer;}
        session_start=speed_sample=esp_timer_get_time();
        engine_mem("before network task");
        bool net_ok=false;
#if RADIO_EXTERNAL_STACKS
        if(external_session)net_ok=network_slot.submit(&net);
        else
#endif
        net_ok=xTaskCreate(network_task,"inet_radio_net",12288,&net,4,nullptr)==pdPASS;
        if(!net_ok){err="Blad zadania sieci";break;}
        engine_mem("network task dispatched");
        net_started=true;
        ESP_LOGI(TAG,"[BUFFER] codec=%s capacity=%u KiB prebuffer=%u%% (%u B)",codec_name,(unsigned)((BUFFER-1)/1024),target_percent(),(unsigned)target_bytes());
        sample_buffer(true);
        net.last_network=esp_timer_get_time();
        // Codec-dependent target; retain underrun history across recovery.
        // If a server ends early, drain whatever audio actually arrived.
        auto prebuffer=[&](bool recovery)->bool{
            char status[96];
            snprintf(status,sizeof(status),"%s do %u%%...",recovery?"Ponowne buforowanie":"Buforowanie",target_percent());
            state(status);
            ESP_LOGI(TAG,"[BUFFER] %s",status);
            size_t previous=xStreamBufferBytesAvailable(net.buffer);
            int64_t progress=esp_timer_get_time();
            while(!stopping&&!net.done&&net.boundary.load()==Network::NO_CHAIN&&xStreamBufferBytesAvailable(net.buffer)<target_bytes()){
                if(pcm_failed){err="Blad PCM/I2S";return false;}
                sample_buffer();
                const size_t available=xStreamBufferBytesAvailable(net.buffer);
                const int64_t now=esp_timer_get_time();
                if(available>previous){previous=available;progress=now;}
                if(now-progress>10000000){err="Brak danych - watchdog bufora";return false;}
                vTaskDelay(pdMS_TO_TICKS(20));
            }
            if(pcm_failed){err="Blad PCM/I2S";return false;}
            sample_buffer();
            if(!stopping)ESP_LOGI(TAG,"[PREBUFFER] ready=%u B target=%u B",(unsigned)xStreamBufferBytesAvailable(net.buffer),(unsigned)target_bytes());
            return !stopping;
        };
        if(!prebuffer(false))break;
        bool failed=false;

        uint64_t input_offset=0;
        bool chain_first_pcm=false;
        int64_t last_pcm=esp_timer_get_time(), first_pcm=0;
        auto switch_chain=[&](){
            if(net.boundary.load()!=input_offset)return true;
            esp_audio_simple_dec_close(dec);dec=nullptr;
            const auto result=esp_audio_simple_dec_open(&cfg,&dec);
            if(result!=ESP_AUDIO_ERR_OK||!dec){err="Blad resetu dekodera OGG";error_detail=std::to_string((int)result);return false;}
            ++net.chains;chain_first_pcm=true;
            br_bytes=consumed_bytes;br_audio=audio_us;
            net.boundary.store(Network::NO_CHAIN);
            ESP_LOGI(TAG,"[OGG CHAIN] decoder reset #%u at offset=%llu; HTTP retained",(unsigned)net.chains,(unsigned long long)input_offset);
            return true;
        };
        while(!stopping&&!failed){
            if(pcm_failed){err="Blad PCM/I2S";failed=true;break;}
            const auto now=esp_timer_get_time();
            sample_buffer();
            if(now-last_pcm>15000000){err="Brak audio - watchdog";break;}
            size_t n=0;
            if(!ogg){
                n=xStreamBufferReceive(net.buffer,in,CAP,pdMS_TO_TICKS(100));
            }else{
                // Snapshot available bytes BEFORE reading the boundary. Producer publishes
                // the offset before emitting new bytes, so this read cannot straddle it.
                size_t available=xStreamBufferBytesAvailable(net.buffer);
                const int64_t deadline=esp_timer_get_time()+100000;
                while(!available&&!net.done&&!stopping&&esp_timer_get_time()<deadline){
                    if(!switch_chain()){failed=true;break;}
                    vTaskDelay(pdMS_TO_TICKS(10));
                    available=xStreamBufferBytesAvailable(net.buffer);
                }
                if(failed||!switch_chain()){failed=true;break;}
                size_t wanted=std::min<size_t>(CAP,available);
                const uint64_t boundary=net.boundary.load();
                if(boundary!=Network::NO_CHAIN&&boundary>input_offset)
                    wanted=static_cast<size_t>(std::min<uint64_t>(wanted,boundary-input_offset));
                if(wanted)n=xStreamBufferReceive(net.buffer,in,wanted,0);
            }
            if(n)input_offset+=n;
            if(!n){
                if(net.done)break;
                // A short network lull covered by queued PCM is not a recovery.
                if(first_pcm&&pcm_reserve_ms()>=radio_pcm_policy::recovery_low_ms){
                    last_pcm=esp_timer_get_time();
                    continue;
                }
                if(first_pcm){
                    const unsigned old=target_percent();
                    if(underruns<3)++underruns;
                    {std::lock_guard<std::mutex>g(lock);++current.buffer_empty_events;current.prebuffer_percent=target_percent();}
                    ESP_LOGW(TAG,"[PREBUFFER ADAPTIVE] network buffer empty: %u%% -> %u%% (%u B)",old,target_percent(),(unsigned)target_bytes());
                }
                sample_buffer();
                if(!prebuffer(true)){failed=true;break;}
                // Waiting for network data is not a decoder stall.
                last_pcm=esp_timer_get_time();
                continue;
            }

            esp_audio_simple_dec_raw_t raw{};raw.buffer=in;raw.len=n;
            raw.eos=(net.boundary.load()==input_offset)||(net.done&&xStreamBufferBytesAvailable(net.buffer)==0);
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
                consumed_bytes+=raw.consumed;
                if(f.decoded_size){
                    esp_audio_simple_dec_info_t i{};
                    if(esp_audio_simple_dec_get_info(dec,&i)!=ESP_AUDIO_ERR_OK||!pcm(out,f.decoded_size,i)){
                        err="Blad PCM/I2S";failed=true;break;
                    }
                    last_pcm=esp_timer_get_time();
                    if(ogg&&(!first_pcm||chain_first_pcm)){
                        Network::Track track;
                        {
                            std::lock_guard<std::mutex> guard(net.tags_lock);
                            auto it=net.tracks.find(net.chains);
                            if(it!=net.tracks.end()){track=std::move(it->second);net.tracks.erase(it);}
                        }
                        split_combined_metadata(track.artist,track.title);
                        {std::lock_guard<std::mutex> guard(lock);current.artist=track.artist;current.title=track.title;}
                        ESP_LOGI(TAG,"[FLAC PLAYING] chain=%u artist=%s | title=%s",(unsigned)net.chains,track.artist.c_str(),track.title.c_str());
                    }
                    if(!first_pcm){first_pcm=last_pcm;playback_started=true;
                        ESP_LOGI(TAG,"[AUDIO] first PCM: %u Hz %u bit %u ch, ICY br=%u decoder br=%u kb/s",(unsigned)i.sample_rate,(unsigned)i.bits_per_sample,(unsigned)i.channel,(unsigned)(headers.bitrate/1000),(unsigned)(i.bitrate/1000));}
                    if(chain_first_pcm){
                        chain_first_pcm=false;
                        ESP_LOGI(TAG,"[OGG CHAIN] playback continued #%u: %u Hz %u bit %u ch",(unsigned)net.chains,(unsigned)i.sample_rate,(unsigned)i.bits_per_sample,(unsigned)i.channel);
                    }
                    decoder_bitrate=i.bitrate;
                    if(last_pcm-first_pcm>=60000000)stable=true;
                    const uint64_t decoded_frames=f.decoded_size/(i.channel*(i.bits_per_sample/8));

                    audio_us+=decoded_frames*1000000ULL/i.sample_rate;
                    state("Odtwarzanie strumienia");
                    if(audio_us-br_audio>=5000000ULL){
                        const uint32_t measured=static_cast<uint32_t>((consumed_bytes-br_bytes)*8000000ULL/(audio_us-br_audio));
                        {std::lock_guard<std::mutex>g(lock);current.bitrate=measured;}
                        if(!br_audio)ESP_LOGI(TAG,"[BITRATE] measured=%u kb/s ICY=%u decoder=%u kb/s",measured/1000,headers.bitrate/1000,decoder_bitrate/1000);
                        br_bytes=consumed_bytes;br_audio=audio_us;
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
    net.cancel=true;
    // The network task owns the HTTP read calls; never close its handle early.
    while(net_started&&!net.done){vTaskDelay(pdMS_TO_TICKS(20));}
    if(net.format_error && net.ogg_error){err="OGG: blad formatu lub ciaglosci";error_detail=net.ogg_error;}
    if(!stopping)ESP_LOGW(TAG,"[SESSION END] reason=%s detail=%s duration=%lld s audio=%llu s RX=%llu B consumed=%llu B read=%d errno=%d complete=%d",err,error_detail.c_str(),(long long)(session_start?(esp_timer_get_time()-session_start)/1000000:0),(unsigned long long)(audio_us/1000000),(unsigned long long)net.received_bytes.load(),(unsigned long long)consumed_bytes,net.read_result.load(),net.read_errno,int(net.body_complete));
    engine_mem("before session cleanup");
    if(dec){esp_audio_simple_dec_close(dec);}
    engine_mem("decoder closed");
    if(h){esp_http_client_close(h);esp_http_client_cleanup(h);}
    engine_mem("audio HTTP closed");
    {std::lock_guard<std::mutex>g(lock);
        live_net_queue=nullptr;
        current.buffer_bytes=0;current.buffer_capacity=0;current.prebuffer_percent=0;current.prebuffer_initial_percent=0;current.network_sample_valid=false;current.network_kbps=0;
        if(!stopping){current.last_error=err;if(!error_detail.empty())current.last_error+=" ("+error_detail+")";}
    }
    if(net.buffer){vStreamBufferDelete(net.buffer);}
    // Only drain on a real HTTP end, not on a manual stop or decoder failure.
    const bool drain=!stopping&&!pcm_failed&&!net.format_error&&net.read_result.load()==0;
    close_dac(drain);
    engine_mem("I2S and PCM closed");
    free(storage);free(in);free(out);
    ESP_LOGI(TAG,"[AUDIO STACK] high water mark=%u B",(unsigned)uxTaskGetStackHighWaterMark(nullptr));
    if(owned!=ESP_AUDIO_TYPE_UNSUPPORT){esp_audio_dec_unregister(owned);}
    return err;
}
void worker_job(void*arg){
    std::unique_ptr<std::string> url(static_cast<std::string*>(arg));
    unsigned attempt=0, underruns=0;
    bool permanent=false;
    const unsigned delays[]={1,3,5,10,30};
    while(!stopping){
        bool stable=false;
        {std::lock_guard<std::mutex>g(lock);
            auto last=std::move(current.last_error);
            const auto retries=current.reconnects, empty=current.buffer_empty_events, gaps=current.pcm_gaps;
            current=Info{};current.status="Laczenie...";current.url=*url;
            current.last_error=std::move(last);current.reconnects=retries;current.buffer_empty_events=empty;current.pcm_gaps=gaps;
        }
        ESP_LOGI(TAG,"[SESSION] attempt=%u original URL=%s",attempt+1,log_url(*url).c_str());
        const char* reason=session(*url,stable,attempt%16,underruns);
        if(stopping)break;
        ESP_LOGW(TAG,"Session interrupted: %s",reason);
        if(std::strcmp(reason,"Nieobslugiwany kodek OGG lub brak obslugi w bibliotece")==0){
            permanent=true;state(reason);ESP_LOGW(TAG,"[RECOVERY] stopped: unsupported codec");break;
        }
        {std::lock_guard<std::mutex>g(lock);++current.reconnects;}
        if(stable)attempt=0;
        unsigned wait=delays[std::min<unsigned>(attempt,4)];
        ESP_LOGW(TAG,"[RECOVERY] retry in %u s",wait);
        if(attempt<1000000)++attempt;
        for(unsigned tick=0;tick<wait*10&&!stopping;++tick){
            if(tick%10==0){char msg[96];snprintf(msg,sizeof(msg),"Ponowne laczenie za %u s",wait-tick/10);state(msg);}
            vTaskDelay(pdMS_TO_TICKS(100));
        }
    }
    url.reset();if(!permanent||stopping)state("Zatrzymano");
    engine_mem("session resources released");
    active=false; // last operation; next job may be submitted immediately
}
void worker(void*arg){worker_job(arg);vTaskDelete(nullptr);}
}
static bool start_impl(const std::string&url,bool prefer_external){
    if(active.exchange(true))return false;
    stopping=false;
    {std::lock_guard<std::mutex>g(lock);current=Info{};current.status="Laczenie...";current.url=url;}
    auto*p=new(std::nothrow)std::string(url);
    bool started=false;
#if RADIO_EXTERNAL_STACKS
    external_session=prefer_external;
    if(p&&external_session){
        engine_mem("before external workers");
        // Allocate both stacks before the first socket / decoder / DMA buffer.
        if(decoder_slot.ensure("rb_decode",24576,5,worker_job)&&
           network_slot.ensure("rb_net",12288,4,network_job)){
            ESP_LOGI(TAG,"[STACK POLICY] decoder=PSRAM network=PSRAM PCM=INTERNAL");
            engine_mem("external workers ready");
            started=decoder_slot.submit(p);
        }
    }else
#else
    (void)prefer_external;
#endif
    if(p){ESP_LOGI(TAG,"[STACK POLICY] decoder=INTERNAL network=INTERNAL PCM=INTERNAL");started=xTaskCreate(worker,"inet_radio",24576,p,5,nullptr)==pdPASS;}
    if(!started){
        delete p;{std::lock_guard<std::mutex>g(lock);current.status="Blad zadania audio";current.last_error=current.status;}active=false;return false;
    }
    return true;
}
bool start(const std::string&url){return start_impl(url,false);}
bool start_with_psram(const std::string&url){return start_impl(url,true);}
void stop(){stopping=true;}
void mute(bool m){muted=m;}
bool running(){return active;}
Info info(){
    std::lock_guard<std::mutex>g(lock);
    Info snapshot=current;
    if(live_net_queue)snapshot.buffer_bytes=static_cast<uint32_t>(xStreamBufferBytesAvailable(live_net_queue));
    if(pcm_queue){
        snapshot.pcm_buffer_bytes=static_cast<uint32_t>(xStreamBufferBytesAvailable(pcm_queue));
        snapshot.pcm_buffer_ms=radio_pcm_policy::duration_ms(snapshot.pcm_buffer_bytes,snapshot.rate);
        snapshot.pcm_output_ready=pcm_started.load();
    }else{
        snapshot.pcm_buffer_bytes=0;snapshot.pcm_buffer_ms=0;snapshot.pcm_output_ready=false;
    }
    return snapshot;
}
}
