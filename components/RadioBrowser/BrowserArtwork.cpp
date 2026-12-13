#include "BrowserArtwork.hpp"
#include "RadioTlsGuard.hpp"
#include "RadioExternalWorker.hpp"
#include "ArtworkJpeg.h"
#include "esp_http_client.h"
#include "esp_crt_bundle.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "cJSON.h"
#include <algorithm>
#include <vector>
#include <iterator>
#include <cctype>
#include <cstring>
#include <cstdlib>
#include <memory>
#include <mutex>
#include <cstdio>
#include <cerrno>
#include <sys/stat.h>
#include "board_storage.h"
namespace browser_artwork {
namespace {
constexpr char TAG[]="RB_ARTWORK";
constexpr size_t SIDE=128, BYTES=SIDE*SIDE*2;
using Pixels=std::shared_ptr<uint16_t>;
// Keep only the pending bitmap; the GUI owns the displayed bitmap.
// Independent cache, 32 slots for tracks and 32 for artist fallbacks.
constexpr unsigned SD_SLOTS=32;
constexpr size_t JPEG_LIMIT=128*1024;
struct Body {
    std::unique_ptr<uint8_t,decltype(&free)> data{nullptr,free};
    size_t size=0;
    bool allocate(size_t cap){data.reset(static_cast<uint8_t*>(heap_caps_malloc(cap+1,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT)));return bool(data);}
    explicit operator bool() const {return data&&size;}
};
void reserve_log(){
    const auto i=radio_engine::info();
    const uint32_t bitrate=i.bitrate>i.declared_bitrate?i.bitrate:i.declared_bitrate;
    const uint32_t net_ms=radio_pcm_policy::network_ms(i.buffer_bytes,bitrate);
    ESP_LOGI(TAG,"[ARTWORK RESERVE] PCM=%u ms NET=%u ms total=%u ms bitrate=%u kb/s output=%d",
        (unsigned)i.pcm_buffer_ms,(unsigned)net_ms,(unsigned)(i.pcm_buffer_ms+net_ms),(unsigned)(bitrate/1000),int(i.pcm_output_ready));
}
void memlog(const char* stage){
    const uint32_t internal=MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT;
    const uint32_t dma=MALLOC_CAP_INTERNAL|MALLOC_CAP_DMA;
    const uint32_t psram=MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT;
    ESP_LOGI(TAG,"[ARTWORK MEM] %s internal=%u largest=%u DMA=%u largest=%u PSRAM=%u largest=%u",stage,
        (unsigned)heap_caps_get_free_size(internal),(unsigned)heap_caps_get_largest_free_block(internal),
        (unsigned)heap_caps_get_free_size(dma),(unsigned)heap_caps_get_largest_free_block(dma),
        (unsigned)heap_caps_get_free_size(psram),(unsigned)heap_caps_get_largest_free_block(psram));
}
std::mutex mutex;
std::string wanted,artist,title;
uint64_t generation=0, completed=0, shown=0;
bool worker_active=false, enabled=false, paused_for_catalog=false;
Pixels ready,preview;
uint64_t preview_generation=0,preview_shown=0;
int64_t retry_at=0;
unsigned failures=0;

Diagnostics diag;
enum class CoverKind : uint8_t { None, Track, Artist, SD };
CoverKind counted=CoverKind::None, ready_kind=CoverKind::None;
uint64_t internet_ms_sum=0;
uint32_t internet_count=0;
int64_t track_started=0;
uint32_t preview_ms=0;
uint32_t elapsed_ms(){return track_started?static_cast<uint32_t>(std::min<int64_t>((esp_timer_get_time()-track_started)/1000,UINT32_MAX)):0;}
void phase(uint64_t id,Phase value,const char* country=nullptr){
    std::lock_guard<std::mutex> g(mutex);
    if(!enabled||generation!=id)return;
    diag.phase=value;
    if(country){diag.country[0]=country[0];diag.country[1]=country[1];diag.country[2]=0;}
}
Phase guard_phase(const char* reason){
    if(strstr(reason,"DMA"))return Phase::GuardDma;
    if(strstr(reason,"internal"))return Phase::GuardRam;
    if(strstr(reason,"reserve")||strstr(reason,"buffer"))return Phase::GuardBuf;
    if(strstr(reason,"busy"))return Phase::GuardBusy;
    if(strstr(reason,"hardware AES"))return Phase::GuardTls;
    return Phase::GuardWait;
}
// Caller holds mutex. Count a displayed track only once, replacing an SD preview
// with the final Internet result if one arrives for the same generation.
void count_display(CoverKind kind){
    if(kind==CoverKind::None||kind==counted)return;
    if(counted==CoverKind::SD && diag.sd) --diag.sd;
    if(kind==CoverKind::SD)++diag.sd;
    else if(kind==CoverKind::Track||kind==CoverKind::Artist){
        if(kind==CoverKind::Track)++diag.tracks;else ++diag.artists;
        internet_ms_sum+=diag.last_ms;++internet_count;
        diag.average_ms=static_cast<uint32_t>(internet_ms_sum/internet_count);
    }
    counted=kind;
}
constexpr size_t WORKER_STACK=8*1024;
#if RADIO_EXTERNAL_STACKS
radio_external::Worker artwork_slot;
constexpr size_t WORKER_RESERVE=1024; // TCB + alignment, no internal stack
#else
constexpr size_t WORKER_RESERVE=WORKER_STACK+352;
#endif
constexpr int64_t RETRY_MAX_US=60000000;

Pixels alloc(size_t bytes){return Pixels(static_cast<uint16_t*>(heap_caps_malloc(bytes,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT)),[](uint16_t*p){free(p);});}
bool valid(uint64_t id){std::lock_guard<std::mutex> g(mutex);return enabled&&generation==id;}
std::string encode(const std::string&s){const char* hex="0123456789ABCDEF";std::string out;for(unsigned char c:s){if((c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9')||c=='-'||c=='_'||c=='.'||c=='~')out+=char(c);else{out+='%';out+=hex[c>>4];out+=hex[c&15];}}return out;}
// Fold Latin accents only for comparison; preserve original display strings.
const char* latin_fold(unsigned cp){
    switch(cp){
    case 0x00C0: return "a";
    case 0x00C1: return "a";
    case 0x00C2: return "a";
    case 0x00C3: return "a";
    case 0x00C4: return "a";
    case 0x00C5: return "a";
    case 0x00C6: return "ae";
    case 0x00C7: return "c";
    case 0x00C8: return "e";
    case 0x00C9: return "e";
    case 0x00CA: return "e";
    case 0x00CB: return "e";
    case 0x00CC: return "i";
    case 0x00CD: return "i";
    case 0x00CE: return "i";
    case 0x00CF: return "i";
    case 0x00D0: return "d";
    case 0x00D1: return "n";
    case 0x00D2: return "o";
    case 0x00D3: return "o";
    case 0x00D4: return "o";
    case 0x00D5: return "o";
    case 0x00D6: return "o";
    case 0x00D8: return "o";
    case 0x00D9: return "u";
    case 0x00DA: return "u";
    case 0x00DB: return "u";
    case 0x00DC: return "u";
    case 0x00DD: return "y";
    case 0x00DE: return "th";
    case 0x00DF: return "ss";
    case 0x00E0: return "a";
    case 0x00E1: return "a";
    case 0x00E2: return "a";
    case 0x00E3: return "a";
    case 0x00E4: return "a";
    case 0x00E5: return "a";
    case 0x00E6: return "ae";
    case 0x00E7: return "c";
    case 0x00E8: return "e";
    case 0x00E9: return "e";
    case 0x00EA: return "e";
    case 0x00EB: return "e";
    case 0x00EC: return "i";
    case 0x00ED: return "i";
    case 0x00EE: return "i";
    case 0x00EF: return "i";
    case 0x00F0: return "d";
    case 0x00F1: return "n";
    case 0x00F2: return "o";
    case 0x00F3: return "o";
    case 0x00F4: return "o";
    case 0x00F5: return "o";
    case 0x00F6: return "o";
    case 0x00F8: return "o";
    case 0x00F9: return "u";
    case 0x00FA: return "u";
    case 0x00FB: return "u";
    case 0x00FC: return "u";
    case 0x00FD: return "y";
    case 0x00FE: return "th";
    case 0x00FF: return "y";
    case 0x0100: return "a";
    case 0x0101: return "a";
    case 0x0102: return "a";
    case 0x0103: return "a";
    case 0x0104: return "a";
    case 0x0105: return "a";
    case 0x0106: return "c";
    case 0x0107: return "c";
    case 0x0108: return "c";
    case 0x0109: return "c";
    case 0x010A: return "c";
    case 0x010B: return "c";
    case 0x010C: return "c";
    case 0x010D: return "c";
    case 0x010E: return "d";
    case 0x010F: return "d";
    case 0x0110: return "d";
    case 0x0111: return "d";
    case 0x0112: return "e";
    case 0x0113: return "e";
    case 0x0114: return "e";
    case 0x0115: return "e";
    case 0x0116: return "e";
    case 0x0117: return "e";
    case 0x0118: return "e";
    case 0x0119: return "e";
    case 0x011A: return "e";
    case 0x011B: return "e";
    case 0x011C: return "g";
    case 0x011D: return "g";
    case 0x011E: return "g";
    case 0x011F: return "g";
    case 0x0120: return "g";
    case 0x0121: return "g";
    case 0x0122: return "g";
    case 0x0123: return "g";
    case 0x0124: return "h";
    case 0x0125: return "h";
    case 0x0128: return "i";
    case 0x0129: return "i";
    case 0x012A: return "i";
    case 0x012B: return "i";
    case 0x012C: return "i";
    case 0x012D: return "i";
    case 0x012E: return "i";
    case 0x012F: return "i";
    case 0x0130: return "i";
    case 0x0131: return "i";
    case 0x0132: return "ij";
    case 0x0133: return "ij";
    case 0x0134: return "j";
    case 0x0135: return "j";
    case 0x0136: return "k";
    case 0x0137: return "k";
    case 0x0139: return "l";
    case 0x013A: return "l";
    case 0x013B: return "l";
    case 0x013C: return "l";
    case 0x013D: return "l";
    case 0x013E: return "l";
    case 0x0141: return "l";
    case 0x0142: return "l";
    case 0x0143: return "n";
    case 0x0144: return "n";
    case 0x0145: return "n";
    case 0x0146: return "n";
    case 0x0147: return "n";
    case 0x0148: return "n";
    case 0x014C: return "o";
    case 0x014D: return "o";
    case 0x014E: return "o";
    case 0x014F: return "o";
    case 0x0150: return "o";
    case 0x0151: return "o";
    case 0x0152: return "oe";
    case 0x0153: return "oe";
    case 0x0154: return "r";
    case 0x0155: return "r";
    case 0x0156: return "r";
    case 0x0157: return "r";
    case 0x0158: return "r";
    case 0x0159: return "r";
    case 0x015A: return "s";
    case 0x015B: return "s";
    case 0x015C: return "s";
    case 0x015D: return "s";
    case 0x015E: return "s";
    case 0x015F: return "s";
    case 0x0160: return "s";
    case 0x0161: return "s";
    case 0x0162: return "t";
    case 0x0163: return "t";
    case 0x0164: return "t";
    case 0x0165: return "t";
    case 0x0168: return "u";
    case 0x0169: return "u";
    case 0x016A: return "u";
    case 0x016B: return "u";
    case 0x016C: return "u";
    case 0x016D: return "u";
    case 0x016E: return "u";
    case 0x016F: return "u";
    case 0x0170: return "u";
    case 0x0171: return "u";
    case 0x0172: return "u";
    case 0x0173: return "u";
    case 0x0174: return "w";
    case 0x0175: return "w";
    case 0x0176: return "y";
    case 0x0177: return "y";
    case 0x0178: return "y";
    case 0x0179: return "z";
    case 0x017A: return "z";
    case 0x017B: return "z";
    case 0x017C: return "z";
    case 0x017D: return "z";
    case 0x017E: return "z";
    case 0x017F: return "s";
    case 0x01A0: return "o";
    case 0x01A1: return "o";
    case 0x01AF: return "u";
    case 0x01B0: return "u";
    case 0x01C4: return "dz";
    case 0x01C5: return "dz";
    case 0x01C6: return "dz";
    case 0x01C7: return "lj";
    case 0x01C8: return "lj";
    case 0x01C9: return "lj";
    case 0x01CA: return "nj";
    case 0x01CB: return "nj";
    case 0x01CC: return "nj";
    case 0x01CD: return "a";
    case 0x01CE: return "a";
    case 0x01CF: return "i";
    case 0x01D0: return "i";
    case 0x01D1: return "o";
    case 0x01D2: return "o";
    case 0x01D3: return "u";
    case 0x01D4: return "u";
    case 0x01D5: return "u";
    case 0x01D6: return "u";
    case 0x01D7: return "u";
    case 0x01D8: return "u";
    case 0x01D9: return "u";
    case 0x01DA: return "u";
    case 0x01DB: return "u";
    case 0x01DC: return "u";
    case 0x01DE: return "a";
    case 0x01DF: return "a";
    case 0x01E0: return "a";
    case 0x01E1: return "a";
    case 0x01E6: return "g";
    case 0x01E7: return "g";
    case 0x01E8: return "k";
    case 0x01E9: return "k";
    case 0x01EA: return "o";
    case 0x01EB: return "o";
    case 0x01EC: return "o";
    case 0x01ED: return "o";
    case 0x01F0: return "j";
    case 0x01F1: return "dz";
    case 0x01F2: return "dz";
    case 0x01F3: return "dz";
    case 0x01F4: return "g";
    case 0x01F5: return "g";
    case 0x01F8: return "n";
    case 0x01F9: return "n";
    case 0x01FA: return "a";
    case 0x01FB: return "a";
    case 0x0200: return "a";
    case 0x0201: return "a";
    case 0x0202: return "a";
    case 0x0203: return "a";
    case 0x0204: return "e";
    case 0x0205: return "e";
    case 0x0206: return "e";
    case 0x0207: return "e";
    case 0x0208: return "i";
    case 0x0209: return "i";
    case 0x020A: return "i";
    case 0x020B: return "i";
    case 0x020C: return "o";
    case 0x020D: return "o";
    case 0x020E: return "o";
    case 0x020F: return "o";
    case 0x0210: return "r";
    case 0x0211: return "r";
    case 0x0212: return "r";
    case 0x0213: return "r";
    case 0x0214: return "u";
    case 0x0215: return "u";
    case 0x0216: return "u";
    case 0x0217: return "u";
    case 0x0218: return "s";
    case 0x0219: return "s";
    case 0x021A: return "t";
    case 0x021B: return "t";
    case 0x021E: return "h";
    case 0x021F: return "h";
    case 0x0226: return "a";
    case 0x0227: return "a";
    case 0x0228: return "e";
    case 0x0229: return "e";
    case 0x022A: return "o";
    case 0x022B: return "o";
    case 0x022C: return "o";
    case 0x022D: return "o";
    case 0x022E: return "o";
    case 0x022F: return "o";
    case 0x0230: return "o";
    case 0x0231: return "o";
    case 0x0232: return "y";
    case 0x0233: return "y";
    case 0x1E9E: return "ss";
    default: return nullptr;
    }
}
std::string normalized(const std::string& s){
    std::string out;
    for(size_t i=0;i<s.size();){
        const size_t begin=i;
        unsigned cp=static_cast<unsigned char>(s[i++]);
        if(cp<128){if(std::isalnum(cp))out+=char(std::tolower(cp));continue;}
        unsigned count=cp>=0xC2&&cp<=0xDF?1:cp>=0xE0&&cp<=0xEF?2:cp>=0xF0&&cp<=0xF4?3:0;
        if(!count||i+count>s.size()){out+=s[begin];continue;}
        cp &= (1U<<(6-count))-1;
        bool ok=true;
        for(unsigned j=0;j<count;++j){unsigned b=static_cast<unsigned char>(s[i+j]);if((b&0xC0)!=0x80){ok=false;break;}cp=(cp<<6)|(b&63);}
        if(!ok){out+=s[begin];continue;}
        i+=count;
        if(cp==0xFEFF||cp==0x2018||cp==0x2019||cp==0x02BC||(cp>=0x300&&cp<=0x36F))continue;
        if(const char* folded=latin_fold(cp))out+=folded;
        else out.append(s,begin,i-begin);
    }
    return out;
}
unsigned guard_delay=10; // only accessed by Artwork worker
unsigned retry_delay(const char* reason){
    if(strcmp(reason,"session younger than 3 s")==0||strcmp(reason,"auxiliary HTTPS busy")==0||strcmp(reason,"PCM output not ready")==0)return 2;
    if(strcmp(reason,"network buffer below 25%")==0||strcmp(reason,"audio reserve too low")==0)return 3;
    return 10;
}
Body get(const std::string& url,size_t limit,uint64_t id,bool& deferred){
    deferred=false;
    if(!valid(id)||url.compare(0,8,"https://")!=0)return {};
    // Never retain an internal stack while waiting for guard admission.
    std::unique_lock<std::mutex> gate(radio_tls_guard::auxiliary_mutex(),std::try_to_lock);
    const char* reason=gate.owns_lock()?radio_tls_guard::blocked(true):"auxiliary HTTPS busy";
    if(!reason){const auto dma=MALLOC_CAP_INTERNAL|MALLOC_CAP_DMA;
        if(heap_caps_get_free_size(dma)<48*1024U)reason="DMA free";
        else if(heap_caps_get_largest_free_block(dma)<36*1024U)reason="DMA largest";
    }
    if(reason){
        deferred=valid(id);
        guard_delay=retry_delay(reason);
        phase(id,guard_phase(reason));
        ESP_LOGI(TAG,"[ARTWORK GUARD] BLOCK: %s (%s)",reason,radio_tls_guard::mode());
        reserve_log();memlog("guard blocked");
        return {};
    }
    if(!valid(id))return {};
    reserve_log();memlog("before HTTPS");
    Body body;
    if(!body.allocate(limit)){ESP_LOGW(TAG,"[ARTWORK] PSRAM allocation failed");return {};}
    esp_http_client_config_t cfg{};cfg.url=url.c_str();cfg.timeout_ms=5000;cfg.crt_bundle_attach=esp_crt_bundle_attach;cfg.disable_auto_redirect=true;cfg.user_agent="ESP32-P4 Internet Radio";
    auto h=esp_http_client_init(&cfg);if(!h){ESP_LOGW(TAG,"[ARTWORK] HTTP init failed");return {};}
    esp_http_client_set_header(h,"Accept-Encoding","identity");
    const int64_t began=esp_timer_get_time();
    bool ok=false;
    bool memory_abort=false;
    const auto opened=esp_http_client_open(h,0);
    if(opened==ESP_OK){
        const auto headers=esp_http_client_fetch_headers(h);
        int status=esp_http_client_get_status_code(h);
        if(headers>=0&&status==200){
            char chunk[1024];
            while(valid(id)&&esp_timer_get_time()-began<12000000){
                const auto dma=MALLOC_CAP_INTERNAL|MALLOC_CAP_DMA;
                if(heap_caps_get_free_size(dma)<48*1024U||heap_caps_get_largest_free_block(dma)<36*1024U){memory_abort=true;break;}
                int n=esp_http_client_read(h,chunk,sizeof(chunk));
                if(n==0){ok=esp_http_client_is_complete_data_received(h);break;}
                if(n<0){ESP_LOGW(TAG,"[ARTWORK] HTTP read failed ret=%d errno=%d",n,errno);break;}
                if(body.size+size_t(n)>limit){ESP_LOGW(TAG,"[ARTWORK] HTTP body too large");break;}
                memcpy(body.data.get()+body.size,chunk,n);body.size+=n;
                if(esp_http_client_is_complete_data_received(h)){ok=true;break;}
            }
        }else ESP_LOGW(TAG,"[ARTWORK] HTTP status=%d headers=%lld",status,(long long)headers);
    }else ESP_LOGW(TAG,"[ARTWORK] HTTP open failed: %s",esp_err_to_name(opened));
    esp_http_client_close(h);esp_http_client_cleanup(h);
    memlog("after HTTPS cleanup");
    if(memory_abort){deferred=valid(id);guard_delay=10;phase(id,Phase::GuardDma);ESP_LOGW(TAG,"[ARTWORK GUARD] DMA reserve dropped during HTTP");return {};}
    if(!ok||!valid(id)){if(!ok)phase(id,Phase::HttpError);return {};}
    body.data.get()[body.size]=0;return body;
}
const char* field(cJSON* item,const char* key){auto*p=cJSON_GetObjectItemCaseSensitive(item,key);return cJSON_IsString(p)&&p->valuestring?p->valuestring:"";}
struct Decode {const Body* data;size_t pos=0;uint16_t* pixels=nullptr;uint64_t id;};
size_t input(JDEC*d,uint8_t*buf,size_t n){auto& x=*static_cast<Decode*>(d->device);n=std::min(n,x.data->size-x.pos);if(buf)memcpy(buf,x.data->data.get()+x.pos,n);x.pos+=n;return n;}
int output(JDEC*d,void*buf,JRECT*r){auto& x=*static_cast<Decode*>(d->device);if(!valid(x.id))return 0;auto*p=static_cast<uint16_t*>(buf);for(unsigned y=r->top;y<=r->bottom;++y){memcpy(x.pixels+size_t(y)*d->width+r->left,p,(r->right-r->left+1)*2);p+=r->right-r->left+1;}return 1;}
Pixels decode(const Body& data,uint64_t id){
    auto work=alloc(16384);if(!work)return {};JDEC d{};Decode x{&data,0,nullptr,id};
    auto result=art_jd_prepare(&d,input,work.get(),16384,&x);
    if(result!=JDR_OK||!d.width||!d.height||d.width>512||d.height>512){ESP_LOGW(TAG,"[ARTWORK] JPEG header error %d (%ux%u)",int(result),unsigned(d.width),unsigned(d.height));return {};}
    auto full=alloc(size_t(d.width)*d.height*2);auto scaled=alloc(BYTES);if(!full||!scaled)return {};x.pixels=full.get();
    result=art_jd_decomp(&d,output,0);if(result!=JDR_OK){ESP_LOGW(TAG,"[ARTWORK] JPEG decode error %d",int(result));return {};}
    for(size_t y=0;y<SIDE;++y)for(size_t col=0;col<SIDE;++col)scaled.get()[y*SIDE+col]=full.get()[(y*d.height/SIDE)*d.width+col*d.width/SIDE];
    ESP_LOGI(TAG,"[ARTWORK] JPEG %ux%u -> 128x128 RGB565",unsigned(d.width),unsigned(d.height));return scaled;
}
// Direct-mapped disk cache, exact key checked to avoid hash collisions.
// Never mount or format the card here. If unavailable, simply skip disk cache.
std::string cache_path(const std::string& key,bool legacy=false){
    uint32_t hash=2166136261U;for(unsigned char c:key){hash^=c;hash*=16777619U;}
    char path[96];snprintf(path,sizeof(path),"%s/%s/%s%02u.cache",BOARD_SD_MOUNT_POINT,legacy?"artwork":"rb_artwork",key.compare(0,7,"artist:")==0?"artist":"slot",(unsigned)(hash%(legacy?16U:SD_SLOTS)));return path;
}
Body read_cache_file(const std::string& key,bool legacy){
    auto path=cache_path(key,legacy);FILE* f=fopen(path.c_str(),"rb");if(!f)return {};
    uint32_t head[3]{};Body body;
    bool ok=fread(head,sizeof(head),1,f)==1&&head[0]==0x41525431U&&head[1]==key.size()&&head[2]>0&&head[2]<=JPEG_LIMIT;
    if(ok){char stored[514];ok=head[1]<sizeof(stored)&&fread(stored,1,head[1],f)==head[1]&&memcmp(stored,key.data(),head[1])==0;}
    if(ok&&body.allocate(head[2])){body.size=fread(body.data.get(),1,head[2],f);ok=body.size==head[2];}else ok=false;
    fclose(f);if(!ok)return {};return body;
}
Body read_cache(const std::string& key){
    auto data=read_cache_file(key,false);
    if(data)return data;
    auto legacy=read_cache_file(key,true);
    if(legacy)ESP_LOGI(TAG,"[ARTWORK] legacy SD cache hit (read only)");
    return legacy;
}
void save_cache(const std::string& key,const Body& data){
    if(!data||data.size>JPEG_LIMIT)return;
    mkdir(BOARD_SD_MOUNT_POINT "/rb_artwork",0775);
    auto path=cache_path(key);auto tmp=path+".tmp";FILE* f=fopen(tmp.c_str(),"wb");if(!f)return;
    const uint32_t head[]={0x41525431U,(uint32_t)key.size(),(uint32_t)data.size};
    bool ok=fwrite(head,sizeof(head),1,f)==1&&fwrite(key.data(),1,key.size(),f)==key.size()&&fwrite(data.data.get(),1,data.size,f)==data.size;
    if(fclose(f)!=0)ok=false;
    if(ok){remove(path.c_str());if(rename(tmp.c_str(),path.c_str())==0){ESP_LOGI(TAG,"[ARTWORK] SD cache saved");return;}}
    remove(tmp.c_str());
}
// Conservative normalization: only recognized version suffixes and artist aliases.
std::string lower_ascii(std::string s){for(char& c:s)if(c>='A'&&c<='Z')c=char(c+32);return s;}
std::string trim(std::string s){auto a=s.find_first_not_of(" \t\r\n");if(a==std::string::npos)return {};return s.substr(a,s.find_last_not_of(" \t\r\n")-a+1);}
// Keep artist and legacy disk keys unchanged; title-only conjunction folding.
std::string title_key(std::string s){
    size_t pos=0;while((pos=s.find('&',pos))!=std::string::npos){s.replace(pos,1," and ");pos+=5;}
    return normalized(s);
}
bool year_tag(const std::string& s){return s.size()==4&&(s.substr(0,2)=="19"||s.substr(0,2)=="20")&&std::all_of(s.begin(),s.end(),[](char c){return c>='0'&&c<='9';});}
struct Track { std::string title, exact; std::vector<std::string> artists; bool variant=false; };
std::string delimit(std::string s){
    s=lower_ascii(s);
    for(const char* marker:{" featuring "," feat. "," feat "," ft. "," ft "," & "," x ",","}){
        size_t pos=0;while((pos=s.find(marker,pos))!=std::string::npos){s.replace(pos,strlen(marker),"|");++pos;}
    }
    return s;
}
void add_artists(Track& t,const std::string& raw){
    auto s=delimit(raw);size_t start=0;
    while(start<=s.size()){
        auto end=s.find('|',start);auto name=normalized(s.substr(start,end==std::string::npos?end:end-start));
        if(!name.empty())t.artists.push_back(name);
        if(end==std::string::npos)break;
        start=end+1;
    }
}
Track track(const std::string& a,std::string s){
    Track t;add_artists(t,a);s=trim(s);t.exact=title_key(s);
    for(unsigned n=0;n<6&&!s.empty();++n){
        size_t pos=std::string::npos;bool bracket=false;
        if(s.back()==')'){pos=s.rfind('(');bracket=true;}
        else if(s.back()==']'){pos=s.rfind('[');bracket=true;}
        else {
            auto low=lower_ascii(s);
            // Bare suffixes are recognized only at word boundaries.
            for(const char* suffix:{" extended version"," extended mix"," radio edit"," radio version"," original mix"," remastered"," extended"}){
                const size_t len=strlen(suffix);
                if(low.size()>len&&low.compare(low.size()-len,len,suffix)==0){s=trim(s.substr(0,s.size()-len));t.variant=true;pos=0;break;}
            }
            if(pos==0)continue;
            pos=s.rfind(" - ");
            for(const char* marker:{" featuring "," feat. "," feat "," ft. "," ft "}){
                auto guest=low.rfind(marker);
                if(guest!=std::string::npos&&guest>0){add_artists(t,s.substr(guest+strlen(marker)));s=trim(s.substr(0,guest));pos=0;break;}
            }
            if(pos==0)continue;
        }
        if(pos==std::string::npos)break;
        auto content=trim(s.substr(pos+(bracket?1:3),bracket?s.size()-pos-2:std::string::npos));
        auto low=lower_ascii(content);bool guest=false;
        for(const char* marker:{"feat. ","feat ","featuring ","ft. ","ft ","duet with "}){
            if(low.find(marker)==0){add_artists(t,content.substr(strlen(marker)));guest=true;break;}
        }
        auto tag=normalized(content);
        const char* versions[]={"extended","extendedmix","extendedversion","extendeddanceversion","radioedit","radioversion","originalmix","originalversion","singleedit","singleversion","albumversion","remastered","remaster","clubmix","12inchmix","7inchmix","12inchversion","7inchversion","maxiversion","longversion","classicversion","specialversion","specialver","originalver","extendedver","albumver","singlever","radiover","clubver","longver","maxiver","officialaudio","officialvideo"};
        bool version=std::any_of(std::begin(versions),std::end(versions),[&](const char* v){return tag==v;});
        // Only a standalone bracketed year or explicit remaster annotation.
        if(bracket&&(year_tag(tag)||(tag.size()==14&&year_tag(tag.substr(0,4))&&tag.substr(4)=="remastered")||(tag.size()==14&&tag.substr(0,10)=="remastered"&&year_tag(tag.substr(10)))||(tag.size()==12&&year_tag(tag.substr(0,4))&&tag.substr(4)=="remaster")||(tag.size()==12&&tag.substr(0,8)=="remaster"&&year_tag(tag.substr(8)))))version=true;
        // Explicit genre annotations and bracketed mix descriptors only.
        if(bracket&&(tag=="italodisco"||tag=="12version"||tag=="7version"||tag=="12mix"||tag=="7mix"||
            (low.size()>=6&&low.compare(low.size()-6,6," remix")==0)||
            (low.size()>=4&&low.compare(low.size()-4,4," mix")==0)))version=true;
        if(!guest&&!version)break;
        t.variant=t.variant||version;s=trim(s.substr(0,pos));
    }
    t.title=s;std::sort(t.artists.begin(),t.artists.end());t.artists.erase(std::unique(t.artists.begin(),t.artists.end()),t.artists.end());return t;
}
std::string base_title(const std::string& s){return track("",s).title;}
std::string lead_artist(const std::string& s){
    auto low=lower_ascii(s);size_t pos=std::string::npos;
    for(const char* marker:{" featuring "," feat. "," feat "," ft. "," ft "," & "," x ",","})pos=std::min(pos,low.find(marker));
    return trim(s.substr(0,pos));
}
unsigned artist_score(const Track&a,const Track&b){
    if(a.artists.empty()||b.artists.empty())return 0;
    if(a.artists==b.artists)return 100;
    if(a.artists.size()==1&&std::includes(b.artists.begin(),b.artists.end(),a.artists.begin(),a.artists.end()))return 85;
    if(b.artists.size()==1&&std::includes(a.artists.begin(),a.artists.end(),b.artists.begin(),b.artists.end()))return 85;
    return 0;
}
unsigned title_score(const Track&a,const Track&b){
    auto x=title_key(a.title),y=title_key(b.title);
    if(!x.empty()&&x==y)return a.exact==b.exact?100:(b.variant?86:(a.variant?90:100));
    // One insertion, deletion or substitution, only for long plain ASCII titles.
    if(x.size()<8||y.size()<8||a.title.find_first_of("()[]")!=std::string::npos||b.title.find_first_of("()[]")!=std::string::npos)return 0;
    if(x.find_first_not_of("abcdefghijklmnopqrstuvwxyz")!=std::string::npos||y.find_first_not_of("abcdefghijklmnopqrstuvwxyz")!=std::string::npos)return 0;
    if(x.size()>y.size())std::swap(x,y);
    if(y.size()-x.size()>1)return 0;
    size_t i=0,j=0;unsigned edits=0;
    while(i<x.size()&&j<y.size()){
        if(x[i]==y[j]){++i;++j;continue;}
        if(++edits>1)return 0;
        if(x.size()==y.size())++i;
        ++j;
    }
    edits+=unsigned(x.size()-i+y.size()-j);
    return edits==1?85:0;
}
bool allowed_image(const std::string& url){
    if(url.compare(0,8,"https://")!=0)return false;
    auto slash=url.find('/',8);if(slash==std::string::npos)return false;
    auto host=url.substr(8,slash-8);const std::string suffix=".mzstatic.com";
    return host.size()>suffix.size()&&host.compare(host.size()-suffix.size(),suffix.size(),suffix)==0&&host.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789.-")==std::string::npos;
}
enum class Result { Found, Missing, Temporary, Deferred };
struct Match {std::string url, fallback;unsigned score=0, fallback_score=0;};
// Keep the response limit unchanged; process small pages to limit JSON heap usage.
Result lookup(const char* country,unsigned limit,const std::string& term,const std::string&a,const std::string&t,uint64_t id,Match& match,bool albums=false){
    bool deferred=false;
    phase(id,Phase::Search,country);
    ESP_LOGI(TAG,"[ARTWORK] SEARCH country=%s limit=%u term=%.160s",country,limit,term.c_str());
    auto body=get(std::string("https://itunes.apple.com/search?entity=")+(albums?"album":"song")+"&media=music&limit="+std::to_string(limit)+"&country="+country+"&term="+encode(term),96*1024,id,deferred);
    if(!body)return deferred?Result::Deferred:Result::Temporary;
    std::unique_ptr<cJSON,decltype(&cJSON_Delete)> json(cJSON_Parse(reinterpret_cast<const char*>(body.data.get())),cJSON_Delete);
    if(!json){ESP_LOGW(TAG,"[ARTWORK] JSON parse/allocation failed");return Result::Temporary;}
    auto* items=cJSON_GetObjectItemCaseSensitive(json.get(),"results");if(!cJSON_IsArray(items))return Result::Temporary;
    ESP_LOGI(TAG,"[ARTWORK] RESULTS: %d",cJSON_GetArraySize(items));
    cJSON* item=nullptr;unsigned index=0,best_rejected=0;std::string rejected;
    const auto wanted_track=track(a,t);
    const auto primary=normalized(lead_artist(a));
    ESP_LOGI(TAG,"[ARTWORK] NORMALIZED title=%.100s artists=%u",wanted_track.title.c_str(),(unsigned)wanted_track.artists.size());
    cJSON_ArrayForEach(item,items){
        if(!valid(id))return Result::Temporary;
        ++index;std::string ca=field(item,"artistName"),ct=field(item,"trackName"),url=field(item,"artworkUrl100");
        const auto candidate=track(ca,ct);
        unsigned as=artist_score(wanted_track,candidate),ts=title_score(wanted_track,candidate),score=(45*as+55*ts)/100;
        bool accepted=!albums&&as>=80&&ts>=75&&score>=85&&normalized(lead_artist(a))==normalized(lead_artist(ca))&&allowed_image(url);
        // Fallback must match the credited primary artist, never merely a guest.
        const auto credited=normalized(lead_artist(ca));
        const unsigned fallback_score=(!primary.empty()&&primary==credited)?(as==100?100:85):0;
        if(fallback_score>match.fallback_score&&allowed_image(url)){match.fallback=url;match.fallback_score=fallback_score;}
        if(index<=3)ESP_LOGI(TAG,"[ARTWORK] #%u A=%u T=%u score=%u %s: %.90s - %.90s",index,as,ts,score,accepted?"ACCEPT":"REJECT",ca.c_str(),ct.c_str());
        if(accepted&&score>match.score){match.url=url;match.score=score;ESP_LOGI(TAG,"[ARTWORK] BEST MATCH #%u score=%u: %.90s - %.90s%s",index,score,ca.c_str(),ct.c_str(),ts<100?" (base/fuzzy title)":"");}
        if(!accepted&&(rejected.empty()||score>best_rejected)){best_rejected=score;rejected=ca+" - "+ct;}
    }
    if(match.url.empty()&&!rejected.empty())ESP_LOGI(TAG,"[ARTWORK] BEST REJECTED score=%u: %.160s",best_rejected,rejected.c_str());
    return match.url.empty()?Result::Missing:Result::Found;
}
struct Negative {std::string key;int64_t expires=0;};
Negative negatives[16];
unsigned negative_slot=0;
struct SearchState { unsigned stage=0; std::string url,fallback; unsigned fallback_score=0; bool cache_checked=false,artist_only=false,artist_cached=false; CoverKind kind=CoverKind::None; unsigned score=0; const char* country=""; };
Result search(const std::string& key,const std::string&a,const std::string&t,uint64_t id,SearchState& state,Pixels& pixels){
    if(!state.cache_checked){
        state.cache_checked=true;
        if(auto data=read_cache(key)){pixels=decode(data,id);if(pixels){state.kind=CoverKind::SD;ESP_LOGI(TAG,"[ARTWORK] SD cache hit");return Result::Found;}}
        ESP_LOGI(TAG,"[ARTWORK] CACHE MISS");
        // Reuse a known artist cover immediately, even when HTTPS is deferred.
        // Keep exact search pending; the preview has a separate publication path.
        const auto artist_key=std::string("artist:")+normalized(lead_artist(a));
        if(auto cached=read_cache(artist_key)){
            auto cover=decode(cached,id);
            if(cover){
                std::lock_guard<std::mutex>g(mutex);
                if(enabled&&generation==id){
                    preview=std::move(cover);preview_generation=id;state.artist_cached=true;preview_ms=elapsed_ms();
                    ESP_LOGI(TAG,"[ARTWORK] MATCH ARTIST ONLY (SD preview; exact search pending)");
                }
            }
        }
        for(const auto& entry:negatives){if(entry.key==key&&entry.expires>esp_timer_get_time()){ESP_LOGI(TAG,"[ARTWORK] Negative cache hit");return state.artist_cached?Result::Found:Result::Missing;}}
    }
    if(!valid(id))return Result::Temporary;
    if(state.url.empty()){
        auto simple=lead_artist(a)+" "+base_title(t);
        const auto fallback_key=std::string("artist:")+normalized(lead_artist(a));
        auto original=a+" "+t;
        while(state.stage<4&&valid(id)){
            unsigned stage=state.stage;
            const char* country=stage<2?"PL":stage==2?"DE":"US";
            unsigned limit=20;
            if(stage==1&&original==simple){++state.stage;continue;}
            const auto& term=stage==0?original:simple;
            Match match;auto r=lookup(country,limit,term,a,t,id,match);
            if(r==Result::Deferred||r==Result::Temporary)return r;
            if(match.fallback_score>state.fallback_score){state.fallback=match.fallback;state.fallback_score=match.fallback_score;}
            if(r==Result::Found){state.url=match.url;state.score=match.score;state.country=country;ESP_LOGI(TAG,"[ARTWORK] MATCH ACCEPTED score=%u",match.score);break;}
            ++state.stage;
            if(state.stage<4)for(unsigned j=0;j<20&&valid(id);++j)vTaskDelay(pdMS_TO_TICKS(100));
        }
        if(state.url.empty()){
            if(!valid(id))return Result::Temporary;
            if(state.artist_cached){negatives[negative_slot++%16]={key,esp_timer_get_time()+1800000000LL};return Result::Found;}
            if(auto cached=read_cache(fallback_key)){
                pixels=decode(cached,id);
                if(pixels){state.kind=CoverKind::SD;negatives[negative_slot++%16]={key,esp_timer_get_time()+1800000000LL};ESP_LOGI(TAG,"[ARTWORK] MATCH ARTIST ONLY (SD cache)");return Result::Found;}
            }
            if(state.fallback.empty()){
                Match albums;auto r=lookup("PL",20,lead_artist(a),a,t,id,albums,true);
                if(r==Result::Deferred||r==Result::Temporary)return r;
                state.fallback=albums.fallback;
            }
            if(state.fallback.empty()){
                negatives[negative_slot++%16]={key,esp_timer_get_time()+1800000000LL};
                return Result::Missing;
            }
            state.url=state.fallback;state.artist_only=true;
            ESP_LOGI(TAG,"[ARTWORK] MATCH ARTIST ONLY");
        }
    }
    phase(id,Phase::Download);
    bool deferred=false;auto data=get(state.url,JPEG_LIMIT,id,deferred);
    if(!data)return deferred?Result::Deferred:Result::Temporary;
    ESP_LOGI(TAG,"[ARTWORK] Download: %u bytes",unsigned(data.size));
    phase(id,Phase::Decode);
    pixels=decode(data,id);if(!pixels){state=SearchState{};return Result::Temporary;}
    if (valid(id)) {
        save_cache(state.artist_only?std::string("artist:")+normalized(lead_artist(a)):key, data);
        if(state.artist_only)negatives[negative_slot++%16]={key,esp_timer_get_time()+1800000000LL};
    }
    state.kind=state.artist_only?CoverKind::Artist:CoverKind::Track;
    return Result::Found;
}
// State lives across transient retries, but never across a metadata generation.
SearchState search_state;
uint64_t state_generation=0;
void artwork_job(void*){
    while(true){std::string key,a,t;uint64_t id;
        {std::lock_guard<std::mutex> g(mutex);if(!enabled||completed==generation||esp_timer_get_time()<retry_at){worker_active=false;break;}id=generation;key=wanted;a=artist;t=title;}
        if(state_generation!=id){search_state=SearchState{};state_generation=id;}
        Pixels p;auto result=search(key,a,t,id,search_state,p);memlog("after attempt");
        const unsigned stack_free=(unsigned)uxTaskGetStackHighWaterMark(nullptr);
        ESP_LOGI(TAG,"[ARTWORK STACK] high water mark=%u B",stack_free);
        if(stack_free<2048U)ESP_LOGW(TAG,"[ARTWORK STACK] low reserve; restore 10 KiB stack");
        {std::lock_guard<std::mutex>g(mutex);if(enabled&&generation==id){
            if(result==Result::Found||result==Result::Missing){
                ready=std::move(p);completed=id;failures=0;
                ready_kind=search_state.kind;
                diag.last_ms=elapsed_ms();diag.score=search_state.score;
                ESP_LOGI(TAG,"[ARTWORK TIME] completed=%u ms kind=%u score=%u",(unsigned)diag.last_ms,(unsigned)ready_kind,diag.score);
                if(ready_kind==CoverKind::Track){diag.phase=Phase::Track;diag.country[0]=search_state.country[0];diag.country[1]=search_state.country[1];diag.country[2]=0;}
                else if(ready_kind==CoverKind::Artist)diag.phase=Phase::Artist;
                else if(ready_kind==CoverKind::SD||search_state.artist_cached){diag.phase=Phase::Cache;if(!ready&&search_state.artist_cached)diag.last_ms=preview_ms;}
                else diag.phase=Phase::Missing;
                if(!ready){
                    if(search_state.artist_cached)ESP_LOGI(TAG,"[ARTWORK] Artist cache retained; exact cover unavailable");
                    else ESP_LOGI(TAG,"[ARTWORK] Fallback icon (all catalogs searched)");
                }
            }
            else {unsigned delay=guard_delay;if(result==Result::Temporary){++diag.errors;if(diag.phase!=Phase::HttpError)diag.phase=Phase::Error;++failures;delay=failures==1?5:failures==2?15:failures==3?30:60;}
                retry_at=esp_timer_get_time()+std::min<int64_t>(int64_t(delay)*1000000,RETRY_MAX_US);
                ESP_LOGI(TAG,"[ARTWORK] %s; retry in %u s; retaining previous cover",result==Result::Deferred?"TLS deferred":"Temporary failure",delay);
            }
        }}
    }
}
#if !RADIO_EXTERNAL_STACKS
void task(void* p){artwork_job(p);vTaskDelete(nullptr);}
#endif
}
Diagnostics diagnostics(){std::lock_guard<std::mutex>g(mutex);auto d=diag;
    switch(d.phase){case Phase::Wait:case Phase::Search:case Phase::Download:case Phase::Decode:
        d.last_ms=elapsed_ms();break;default:break;}
    return d;
}
void reset_diagnostics(){stop();std::lock_guard<std::mutex>g(mutex);diag=Diagnostics{};counted=ready_kind=CoverKind::None;internet_ms_sum=0;internet_count=0;track_started=0;preview_ms=0;}
bool non_music_metadata(const std::string& a,const std::string& t){
    const auto alow=normalized(a), low=lower_ascii(trim(t)), key=normalized(t);
    // Match explicit announcement markers, not arbitrary substrings of song titles.
    return (alow=="eskawarszawa"&&(key=="hitynaczasie"||key.find("pobierzapk")==0))||key.find("pobierzapkeisluchaj")==0||alow=="unknown"||alow=="4streampl"||alow=="jingle"||alow=="jingiel"||alow=="dzingiel"||alow=="reklama"||alow=="advertisement"||key=="hourjingle"||key=="jingle"||key=="jingiel"||key=="dzingiel"||key=="reklama"||key=="advertisement"||low.find("tiktok @")==0||key.find("serwisinformacyjny")==0||key.find("wiadomosciogodzinie")==0||low.find("news bulletin")==0||low.find("station ident")==0||low.find("commercial break")==0||low.find("werbeblock")==0;
}
// Conservative gate: accept only two separate music fields. No reconstruction
// of scrolling station announcements, embedded metadata records or URLs.
bool clean_metadata(const std::string& a,const std::string& t){
    if(a.size()>96||t.size()>128||non_music_metadata(a,t))return false;
    const auto ak=normalized(a),tk=normalized(t);
    if(ak.empty()||tk.empty()||ak==tk||ak=="variousartists"||ak=="powerplay"||ak=="unknownartist"||tk=="unknowntitle")return false;
    if(std::all_of(ak.begin(),ak.end(),[](unsigned char c){return c>='0'&&c<='9';}))return false;
    for(const auto* field:{&a,&t}){
        const auto low=lower_ascii(*field);
        if(low.find("http://")!=std::string::npos||low.find("https://")!=std::string::npos||low.find("www.")!=std::string::npos||low.find(".com")!=std::string::npos||low.find(".net")!=std::string::npos||low.find(".pl")!=std::string::npos||low.find(".fm")!=std::string::npos||low.find(".org")!=std::string::npos||low.find(".de")!=std::string::npos||low.find(".info")!=std::string::npos||low.find(".radio")!=std::string::npos||low.find(" | ")!=std::string::npos||low.find('|')!=std::string::npos||low.find('*')!=std::string::npos||low.find(" - ")!=std::string::npos||low.find("tiktok @")!=std::string::npos||low.find("you are listening to ")==0||low.find("now playing:")==0||low.find_first_of("\r\n\t")!=std::string::npos)return false;
    }
    return true;
}
void request(const std::string& raw_a,const std::string& raw_t){
    auto strip_bom=[](std::string v){if(v.compare(0,3,"\xEF\xBB\xBF")==0)v.erase(0,3);return trim(v);};
    const auto a=strip_bom(raw_a);auto t=strip_bom(raw_t);
    for(const char* suffix:{" [official audio]"," [official video]"}){const auto low=lower_ascii(t);const auto n=strlen(suffix);if(low.size()>n&&low.compare(low.size()-n,n,suffix)==0){t=trim(t.substr(0,t.size()-n));break;}}

    const auto low=lower_ascii(t);
    const bool non_music=!clean_metadata(a,t);
    if(non_music||trim(a).empty()||trim(t).empty()||a=="-"||t=="-"||a.size()>256||t.size()>256||low.find("du h\xC3\xB6rst ")==0||low.find("you are listening to ")==0){
        // Clear obsolete artwork for station announcements, and cancel stale work.
        std::lock_guard<std::mutex>g(mutex);if(enabled||paused_for_catalog){ESP_LOGI(TAG,"[ARTWORK] metadata ignored: %.80s - %.80s",a.c_str(),t.c_str());diag.phase=Phase::Idle;enabled=false;paused_for_catalog=false;wanted.clear();artist.clear();title.clear();ready.reset();preview.reset();preview_generation=0;preview_shown=0;++generation;completed=generation;}return;
    }
    const std::string key=a+"\n"+t;
    std::lock_guard<std::mutex>g(mutex);
    if(!enabled||key!=wanted){const bool resume=paused_for_catalog&&key==wanted;paused_for_catalog=false;enabled=true;wanted=key;artist=a;title=t;++generation;if(!resume)++diag.total;diag.phase=Phase::Wait;diag.last_ms=0;diag.score=0;diag.country[0]=0;if(!resume)counted=CoverKind::None;ready_kind=CoverKind::None;track_started=esp_timer_get_time();preview_ms=0;ready.reset();preview.reset();preview_generation=0;preview_shown=0;retry_at=track_started+1500000;failures=0;ESP_LOGI(TAG,"[ARTWORK] %s: %.120s - %.120s",resume?"RESUME TRACK":"NEW TRACK",a.c_str(),t.c_str());}
    if(!worker_active&&completed!=generation&&esp_timer_get_time()>=retry_at){
        {
            const auto dma=MALLOC_CAP_INTERNAL|MALLOC_CAP_DMA;
            // Even local cache work waits for a stable session in FIX15.
            // Always protect internal RAM/DMA before dispatching Artwork.
            const auto ram=MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT;
            // Check session age, PCM readiness and reserve on every launch,
            // not just after a previously deferred HTTPS operation.
            const char* reason=radio_tls_guard::blocked(true,WORKER_RESERVE);
            if(!reason&&heap_caps_get_free_size(ram)<48*1024U+WORKER_RESERVE)reason="internal free";
            if(!reason&&heap_caps_get_largest_free_block(ram)<16*1024U)reason="internal largest";
            if(!reason&&heap_caps_get_free_size(dma)<64*1024U)reason="DMA free";
            if(!reason&&heap_caps_get_largest_free_block(dma)<48*1024U)reason="DMA largest";
            if(reason){diag.phase=guard_phase(reason);ESP_LOGI(TAG,"[ARTWORK GUARD] preflight BLOCK: %s (includes worker reserve %u B)",reason,(unsigned)WORKER_RESERVE);reserve_log();memlog("preflight");retry_at=esp_timer_get_time()+int64_t(retry_delay(reason))*1000000;return;}
        }
        memlog("before worker launch");
        worker_active=true;
        bool started=false;
#if RADIO_EXTERNAL_STACKS
        started=artwork_slot.ensure("rb_artwork",WORKER_STACK,2,artwork_job)&&artwork_slot.submit(&artwork_slot);
#else
        started=xTaskCreate(task,"rb_artwork",WORKER_STACK,nullptr,2,nullptr)==pdPASS;
#endif
        if(!started){worker_active=false;++diag.errors;diag.phase=Phase::Error;retry_at=esp_timer_get_time()+10000000;ESP_LOGW(TAG,"[ARTWORK] Task creation failed; retry in 10 s");}}
}
void pause_for_catalog(){
    std::lock_guard<std::mutex>g(mutex);
    if(!enabled)return;
    if(completed==generation){ESP_LOGI(TAG,"[ARTWORK] catalog: completed result retained (no reload)");return;}
    enabled=false;paused_for_catalog=true;ready.reset();preview.reset();preview_generation=0;preview_shown=0;
    ++generation;completed=generation;shown=generation;retry_at=0;failures=0;diag.phase=Phase::Idle;
    ESP_LOGI(TAG,"[ARTWORK] pending request cancelled for catalog; keep bitmap");
}
bool busy(){std::lock_guard<std::mutex>g(mutex);return worker_active;}
void stop(){std::lock_guard<std::mutex>g(mutex);diag.phase=Phase::Idle;enabled=false;paused_for_catalog=false;wanted.clear();artist.clear();title.clear();ready.reset();preview.reset();preview_generation=0;preview_shown=0;++generation;completed=generation;retry_at=0;failures=0;}

int poll(uint16_t*pixels){
    Pixels p;bool is_preview=false;
    {
        std::lock_guard<std::mutex>g(mutex);
        if(completed==generation&&shown!=generation){
            shown=generation;
            if(ready){p=std::move(ready);preview.reset();diag.last_ms=elapsed_ms();count_display(ready_kind); }
            else if(preview_generation==generation){
                if(preview){p=std::move(preview);preview_shown=generation;is_preview=true;preview_ms=elapsed_ms();if(diag.phase==Phase::Cache)diag.last_ms=preview_ms;count_display(CoverKind::SD);}
                else if(preview_shown==generation)return 0; // keep the already displayed artist cover
            }
        }else if(preview_generation==generation&&preview&&preview_shown!=generation){
            p=std::move(preview);preview_shown=generation;is_preview=true;preview_ms=elapsed_ms();if(diag.phase==Phase::Cache)diag.last_ms=preview_ms;count_display(CoverKind::SD);
        }else return 0;
    }
    if(!p)return -1;
    memcpy(pixels,p.get(),BYTES);p.reset();memlog("bitmap transferred; temporary released");
    ESP_LOGI(TAG,"[ARTWORK] Display updated%s",is_preview?" (artist cache preview)":"");return 1;
}
}
