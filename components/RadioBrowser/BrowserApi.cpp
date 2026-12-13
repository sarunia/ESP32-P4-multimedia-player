#include "BrowserApi.hpp"
#include "BrowserHeapInfo.hpp"
#include "BrowserHeapTrace.hpp"
#include "BrowserFavorites.hpp"
#include "RadioEngine.hpp"
#include "RadioTlsGuard.hpp"
#include "esp_http_client.h"
#include "esp_crt_bundle.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "cJSON.h"
#include "sdkconfig.h"
#include <atomic>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <mutex>
#include <new>

// External stacks are opt-in in ESP-IDF 5.5. Require both code and rodata
// XIP to avoid depending on an inaccessible PSRAM stack during flash writes.
// This does not change the default stack placement of any other task.
#if defined(CONFIG_FREERTOS_TASK_CREATE_ALLOW_EXT_MEM) && CONFIG_FREERTOS_TASK_CREATE_ALLOW_EXT_MEM && \
    defined(configSUPPORT_STATIC_ALLOCATION) && configSUPPORT_STATIC_ALLOCATION && \
    ((defined(CONFIG_SPIRAM_XIP_FROM_PSRAM) && CONFIG_SPIRAM_XIP_FROM_PSRAM) || \
     (defined(CONFIG_SPIRAM_FETCH_INSTRUCTIONS) && CONFIG_SPIRAM_FETCH_INSTRUCTIONS && \
      defined(CONFIG_SPIRAM_RODATA) && CONFIG_SPIRAM_RODATA))
#define RB_API_PSRAM_STACK 1
#else
#define RB_API_PSRAM_STACK 0
#endif

namespace browser_api {
namespace {
constexpr char TAG[]="RB_API";
constexpr size_t response_limit=384*1024;
constexpr size_t internal_worker_stack=7*1024;
constexpr size_t psram_worker_stack=8*1024;
constexpr size_t worker_stack=RB_API_PSRAM_STACK?psram_worker_stack:internal_worker_stack;
constexpr size_t task_overhead=1024;
#if RB_API_PSRAM_STACK
// Reserve internal space for the TCB even after the one persistent task
// exists. Its actual allocation is measured, not assumed.
constexpr size_t launch_total_extra=sizeof(StaticTask_t)+128>task_overhead?sizeof(StaticTask_t)+128:task_overhead;
constexpr size_t launch_largest_extra=launch_total_extra;
#else
constexpr size_t launch_total_extra=internal_worker_stack+task_overhead;
// The stack need not come from the largest block. Only soften the initial
// contiguous-block admission, never the active HTTP/SDIO floors. Recheck
// the real heap after task creation, before opening any socket.
constexpr size_t launch_largest_extra=2*1024;
#endif
constexpr size_t dma_floor=64*1024, dma_largest_floor=40*1024;
constexpr size_t max_batches=6;
// Emergency profile is restricted to stopped audio + external API stack.
// Total DMA/RAM floors do NOT change; 32 KiB is an experimental contiguous
// reserve, not a physical reservation or guaranteed SDIO minimum.
constexpr size_t stopped_largest_floor=32*1024;
bool stopped_profile_allowed(){return RB_API_PSRAM_STACK && !radio_engine::running();}
size_t largest_floor(bool relaxed){return relaxed&&stopped_profile_allowed()?stopped_largest_floor:dma_largest_floor;}
// Conservative experimental batching, evaluated again before every request.
unsigned adaptive_batch(){
    const auto dma=MALLOC_CAP_INTERNAL|MALLOC_CAP_DMA;
    const auto free=heap_caps_get_free_size(dma), largest=heap_caps_get_largest_free_block(dma);
    if(stopped_profile_allowed()&&(largest<48*1024U||free<72*1024U))return 10U;
    return free>=80*1024U&&largest>=56*1024U?33U:20U;
}
// Conservative admission, not a reservation: the SDIO driver can still
// allocate asynchronously. Total free and largest-block budgets differ
// because allocating the task does not necessarily split the largest block.
struct GuardStatus {const char* reason;size_t available,required;};
GuardStatus memory_status(size_t extra=0,size_t largest_extra=0,bool relaxed=false){
    const auto ram=MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT;
    const auto dma=MALLOC_CAP_INTERNAL|MALLOC_CAP_DMA;
    const GuardStatus checks[]={
        {"RAM free",heap_caps_get_free_size(ram),dma_floor+16*1024+extra},
        {"RAM largest",heap_caps_get_largest_free_block(ram),largest_floor(relaxed)+largest_extra},
        {"DMA free",heap_caps_get_free_size(dma),dma_floor+extra},
        {"DMA largest (SDIO)",heap_caps_get_largest_free_block(dma),largest_floor(relaxed)+largest_extra}};
    for(const auto& c:checks)if(c.available<c.required)return c;
    return {nullptr,0,0};
}
const char* memory_guard(bool relaxed=false){
    if(relaxed&&!stopped_profile_allowed())return "audio started during stopped profile";
    return memory_status(0,0,relaxed).reason;
}
GuardStatus launch_status(){return memory_status(launch_total_extra,launch_largest_extra,adaptive_batch()==10U);}
constexpr uint32_t search_reserve_ms=1200, click_reserve_ms=2000;
// In these snapshots bitrate is bits/s, not kbit/s.
void memlog(const char* stage){
    const auto ram=MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT;
    const auto dma=MALLOC_CAP_INTERNAL|MALLOC_CAP_DMA;
    ESP_LOGI(TAG,"[MEM] %s internal=%u largest=%u DMA=%u largest=%u PSRAM=%u",stage,
        (unsigned)heap_caps_get_free_size(ram),(unsigned)heap_caps_get_largest_free_block(ram),
        (unsigned)heap_caps_get_free_size(dma),(unsigned)heap_caps_get_largest_free_block(dma),
        (unsigned)heap_caps_get_free_size(MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT));
}
constexpr const char* servers[]={"https://de1.api.radio-browser.info","https://nl1.api.radio-browser.info","https://at1.api.radio-browser.info"};
std::atomic<bool> active{false},cancelled{false};
std::mutex result_mutex;
Result result;
bool ready=false;
struct Job {Query query;std::string click_uuid;};
// Explicit PSRAM allocation for the request descriptor, no internal fallback.
// String payloads continue to use the project's normal allocator policy.
struct JobDelete {void operator()(Job* p)const{if(p){p->~Job();std::free(p);}}};
using JobPtr=std::unique_ptr<Job,JobDelete>;
using Buffer=std::unique_ptr<char,decltype(&std::free)>;
struct Http {
    esp_http_client_handle_t h=nullptr;
    ~Http(){if(h){esp_http_client_close(h);esp_http_client_cleanup(h);}}
};
const char* admission(bool click=false,bool relaxed=false){
    if(const char* why=memory_guard(relaxed))return why;
    if(heap_caps_get_free_size(MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT)<512*1024)return "PSRAM free";
    const bool playing=radio_engine::running();
    if(const char* reason=radio_tls_guard::blocked(playing))return reason;
    if(playing){
#if !defined(CONFIG_MBEDTLS_EXTERNAL_MEM_ALLOC) || !CONFIG_MBEDTLS_EXTERNAL_MEM_ALLOC
        return "TLS PSRAM disabled";
#endif
        const auto i=radio_engine::info();
        if(!i.pcm_output_ready||i.pcm_buffer_ms<300)return "PCM below 300 ms";
        const uint32_t bitrate=std::max(i.bitrate,i.declared_bitrate);
        if(bitrate){
            const bool hires=i.rate>96000||bitrate>2000000;
            const bool lossless=i.format.find("FLAC")!=std::string::npos;
            const uint32_t target=(click||hires||lossless)?click_reserve_ms:search_reserve_ms;
            if(uint64_t(i.buffer_bytes)*8000/bitrate+i.pcm_buffer_ms<target)
                return target==search_reserve_ms?"audio reserve below 1.2 s":"audio reserve below 2 s";
        }else if(!i.buffer_capacity||i.buffer_bytes<i.buffer_capacity/2)return "unknown bitrate reserve";
    }
    return nullptr;
}
void reserve_log(const char* stage,bool click){
    const auto i=radio_engine::info();
    const uint32_t br=std::max(i.bitrate,i.declared_bitrate);
    const uint32_t net=br?static_cast<uint32_t>(uint64_t(i.buffer_bytes)*8000/br):0;
    const unsigned target=(click||i.rate>96000||br>2000000||i.format.find("FLAC")!=std::string::npos)?click_reserve_ms:search_reserve_ms;
    ESP_LOGI(TAG,"[RESERVE] %s playing=%d PCM=%u NET=%u total=%u target=%u bitrate=%u rate=%u",stage,int(radio_engine::running()),(unsigned)i.pcm_buffer_ms,(unsigned)net,(unsigned)(net+i.pcm_buffer_ms),target,(unsigned)(br/1000),(unsigned)i.rate);
}
// Do not hold the auxiliary mutex while waiting; weather, calendar and
// artwork all use the same mutex. Live audio never takes this mutex.
bool acquire(std::unique_lock<std::mutex>& gate,std::string& reason,bool click,bool relaxed=false){
    const auto until=esp_timer_get_time()+(click?500000LL:3000000LL);
    while(!cancelled&&esp_timer_get_time()<until){
        if(gate.try_lock()){
            if(const char* why=admission(click,relaxed)){reason=why;gate.unlock();}
            else{reserve_log("admitted",click);return true;}
        }else reason="auxiliary HTTPS busy";
        vTaskDelay(pdMS_TO_TICKS(200));
    }
    if(cancelled)reason="Anulowano";
    reserve_log(reason.c_str(),click);
    return false;
}
bool fetch(const std::string& url,char* body,size_t cap,size_t& n,std::string& error,bool relaxed=false){
    n=0;if(cancelled){error="Anulowano";return false;}
    if(const char* why=memory_guard(relaxed)){error=std::string("GUARD: ")+why;return false;}
    esp_http_client_config_t cfg{};
    cfg.url=url.c_str();cfg.timeout_ms=3500;cfg.crt_bundle_attach=esp_crt_bundle_attach;
    cfg.user_agent="ESP32-P4-MultimediaPlayer-RadioBrowser/0.1-FIX15 (github.com/sarunia/ESP32-P4-multimedia-player)";
    cfg.buffer_size=2048;cfg.buffer_size_tx=2048;cfg.disable_auto_redirect=true;
    Http http;http.h=esp_http_client_init(&cfg);
    if(!http.h){error="HTTP init";return false;}
    esp_http_client_set_header(http.h,"Accept-Encoding","identity");
    esp_http_client_set_header(http.h,"Accept","application/json");
    if(const char* why=memory_guard(relaxed)){error=std::string("GUARD: ")+why;return false;}
    const auto start=esp_timer_get_time();
    auto last_guard=start;
    size_t next_sample=4096, next_yield=4096;
    const auto opened=esp_http_client_open(http.h,0);
    rb_heap::log(TAG,"HTTP open returned");
    if(opened!=ESP_OK){error=std::string("HTTP open: ")+esp_err_to_name(opened);return false;}
    if(const char* why=memory_guard(relaxed)){error=std::string("GUARD: ")+why;return false;}
    const auto length=esp_http_client_fetch_headers(http.h);
    rb_heap::log(TAG,"HTTP headers returned");
    if(const char* why=memory_guard(relaxed)){error=std::string("GUARD: ")+why;return false;}
    const int status=esp_http_client_get_status_code(http.h);
    if(status!=200){error="HTTP "+std::to_string(status);return false;}
    if(length>0&&static_cast<uint64_t>(length)>cap){error="Limit odpowiedzi JSON";return false;}
    for(;;){
        if(cancelled){error="Anulowano";return false;}
        if(esp_timer_get_time()-start>10000000){error="Timeout API";return false;}
        if(const char* why=memory_guard(relaxed)){error=std::string("GUARD: ")+why;return false;}
        if(n==cap){if(!esp_http_client_is_complete_data_received(http.h)){error="Limit odpowiedzi JSON";return false;}break;}
        const int got=esp_http_client_read(http.h,body+n,static_cast<int>(std::min<size_t>(cap-n,2048)));
        if(got<0){error="HTTP read";return false;}
        if(!got)break;
        n+=static_cast<size_t>(got);
        if(n>=next_sample){
            ESP_LOGI(TAG,"[RX] bytes=%u DMA=%u largest=%u elapsed_ms=%u",(unsigned)n,(unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL|MALLOC_CAP_DMA),(unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL|MALLOC_CAP_DMA),(unsigned)((esp_timer_get_time()-start)/1000));
            next_sample=(n/4096+1)*4096;
        }
        if(n>=next_yield){next_yield=(n/4096+1)*4096;vTaskDelay(std::max<uint32_t>(1,pdMS_TO_TICKS(20)));}
        // If another task consumes memory or PCM reserve falls during search,
        // abort at the next read boundary, rather than retrying endlessly.
        const auto now=esp_timer_get_time();
        if(now-last_guard>=150000){
            last_guard=now;
            if(radio_engine::running()){
                const auto i=radio_engine::info();
                if(i.pcm_output_ready&&i.pcm_buffer_ms<120){error="GUARD: PCM reserve fell";return false;}
            }
            if(const char* why=memory_guard(relaxed)){error=std::string("GUARD: ")+why;return false;}
        }
    }
    if(!esp_http_client_is_complete_data_received(http.h)){error="Niepelna odpowiedz HTTP";return false;}
    ESP_LOGI(TAG,"[RX END] bytes=%u DMA=%u largest=%u elapsed_ms=%u",(unsigned)n,(unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL|MALLOC_CAP_DMA),(unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL|MALLOC_CAP_DMA),(unsigned)((esp_timer_get_time()-start)/1000));
    body[n]=0;return true;
}
std::string get_string(const cJSON* o,const char* key){const auto* j=cJSON_GetObjectItemCaseSensitive(o,key);return cJSON_IsString(j)&&j->valuestring?j->valuestring:"";}
unsigned get_num(const cJSON* o,const char* key){const auto* j=cJSON_GetObjectItemCaseSensitive(o,key);return cJSON_IsNumber(j)&&j->valuedouble>=0&&j->valuedouble<=10000?static_cast<unsigned>(j->valuedouble):0;}
bool parse(char* body,size_t n,Result& r,unsigned limit){
    auto& rows=r.stations;const size_t previous=rows.size();rows.reserve(page_size);unsigned raw=0,skip=0;
    unsigned invalid=0,hls=0,codec=0,broken=0,rate=0,duplicate=0;
    const bool ok=visit_array(body,n,[&](size_t begin,size_t end){
        if(cancelled||++raw>limit)return false;
        const char saved=body[end];body[end]=0;
        const char* parsed_end=nullptr;
        std::unique_ptr<cJSON,decltype(&cJSON_Delete)> obj(cJSON_ParseWithOpts(body+begin,&parsed_end,1),cJSON_Delete);
        body[end]=saved;
        if(!obj||!cJSON_IsObject(obj.get()))return false;
        Station s;
        s.uuid=lower(get_string(obj.get(),"stationuuid"));
        s.name=trim(get_string(obj.get(),"name"));
        s.url=get_string(obj.get(),"url");
        const auto resolved=get_string(obj.get(),"url_resolved");
        s.country=upper(get_string(obj.get(),"countrycode"));if(!country_valid(s.country))s.country.clear();
        s.codec=upper(get_string(obj.get(),"codec"));s.bitrate=get_num(obj.get(),"bitrate");
        if(!url_valid(s.url))s.url=resolved;
        if(url_valid(resolved)&&resolved!=s.url&&!hls_url(resolved))s.alternate_url=resolved;
        // Exclusive reasons, so their sum equals skipped. Keep original URL
        // for PLS/redirect handling; use resolved if only the original is invalid.
        unsigned* reject=nullptr;
        if(!browser_favorites::valid(s))reject=&invalid;
        else if(get_num(obj.get(),"hls")!=0||hls_url(s.url)||hls_url(resolved))reject=&hls;
        else if(!supported_codec(s.codec))reject=&codec;
        else if(r.query.hide_broken&&get_num(obj.get(),"lastcheckok")!=1)reject=&broken;
        else if((r.query.min_bitrate&&s.bitrate<r.query.min_bitrate)||(r.query.max_bitrate&&s.bitrate>r.query.max_bitrate))reject=&rate;
        else if(std::any_of(rows.begin(),rows.end(),[&](const Station& old){return same(old,s);}))reject=&duplicate;
        if(reject){++*reject;++skip;return true;}
        rows.push_back(std::move(s));return true;
    });
    if(!ok){rows.resize(previous);return false;}
    ESP_LOGI(TAG,"[FILTER] invalid=%u HLS=%u codec=%u broken=%u bitrate=%u duplicate=%u",invalid,hls,codec,broken,rate,duplicate);
    r.raw_count+=raw;r.skipped+=skip;r.next_offset=raw_offset(r.query)+r.raw_count;
    r.has_next=raw==limit&&r.query.page<999&&r.next_offset<=max_raw_offset;
    return true;
}
void process_job(void* arg){
    {
        JobPtr job(static_cast<Job*>(arg));
        const bool click=!job->click_uuid.empty();Result r;r.query=job->query;
        memlog(click?"click worker":"search worker");
        std::unique_lock<std::mutex> gate(radio_tls_guard::auxiliary_mutex(),std::defer_lock);
        std::string reason;
        bool fragmented=!click&&adaptive_batch()==10U;
        bool admitted=acquire(gate,reason,click,fragmented);
        if(!admitted&&!fragmented&&!click&&!cancelled&&stopped_profile_allowed()&&adaptive_batch()==10U&&!memory_guard(true)){
            fragmented=true;
            ESP_LOGI(TAG,"[PROFILE] downgrade before HTTP");
            admitted=acquire(gate,reason,click,true);
        }
        if(!admitted)r.error="GUARD: "+reason;
        else{
            // Fixed named HTTPS mirrors for this TEST; no IP URLs (TLS SNI).
            // Only retry search. Never resend a click after ambiguous failure.
            const size_t cap=click?4096:response_limit;
            Buffer body(static_cast<char*>(heap_caps_malloc(cap+1,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT)),std::free);
            if(!body)r.error="Brak bufora PSRAM";
            else{
                // Logical page: consume at most six adaptive raw batches. Request only
                // remaining slots, so no accepted record is dropped at a boundary.
                // Offset advances by raw records, including rejected duplicates.
                r.next_offset=raw_offset(r.query);
                const auto fill_started=esp_timer_get_time();
                unsigned batch_budget=fragmented?12U:max_batches;
                int64_t fill_budget=fragmented?12000000LL:6000000LL;
                ESP_LOGI(TAG,"[PROFILE] %s batch=%u largest_floor=%u",fragmented?"STOPPED FRAGMENTED":"NORMAL",adaptive_batch(),(unsigned)largest_floor(fragmented));
                unsigned completed_batches=0;
                size_t preferred=0;
                for(unsigned batch=0;batch<(click?1U:batch_budget)&&!cancelled;){
                    const unsigned limit=click?1U:std::min<unsigned>(fragmented?10U:adaptive_batch(),page_size-static_cast<unsigned>(r.stations.size()));
                    if(!limit)break;
                    if(batch&&(!r.has_next||esp_timer_get_time()-fill_started>fill_budget))break;
                    Query request=job->query;request.offset=r.next_offset;
                    const auto path=click?"/json/url/"+job->click_uuid:search_path(request,limit);
                    bool success=false;
                    const size_t server_count=sizeof(servers)/sizeof(servers[0]);
                    // Additional fill batches only use last successful mirror;
                    // preserve usable partial results instead of long retries.
                    const size_t attempts=(click||batch)?1U:server_count;
                    for(size_t attempt=0;attempt<attempts&&!cancelled;++attempt){
                        if(const char* why=admission(click,fragmented)){r.error=std::string("GUARD: ")+why;break;}
                        const size_t server=(preferred+attempt)%server_count;
                        r.server=servers[server];size_t n=0;r.error.clear();
                        ESP_LOGI(TAG,"[%s] mirror=%s page=%u batch=%u offset=%u limit=%u",click?"CLICK":"SEARCH",r.server.c_str(),r.query.page+1,batch+1,request.offset,limit);
                        rb_heap::log(TAG,"before HTTP");
                        const auto dma_before=heap_caps_get_free_size(MALLOC_CAP_INTERNAL|MALLOC_CAP_DMA);
                        bool fetched=false;size_t dma_after=0;
                        {rb_trace::Window trace(!radio_engine::running()&&!click);
                         fetched=fetch(r.server+path,body.get(),cap,n,r.error,fragmented);
                         dma_after=heap_caps_get_free_size(MALLOC_CAP_INTERNAL|MALLOC_CAP_DMA);}

                        ESP_LOGI(TAG,"[HTTP DELTA] free DMA before=%u after=%u delta=%d bytes=%u limit=%u",(unsigned)dma_before,(unsigned)dma_after,(int)(int64_t(dma_after)-int64_t(dma_before)),(unsigned)n,limit);
                        (void)dma_before;(void)dma_after;
                        if(fetched){
                            memlog("HTTP closed");rb_heap::log(TAG,"HTTP closed");
                            if(click||parse(body.get(),n,r,limit)){memlog("JSON parsed");rb_heap::log(TAG,"JSON parsed");r.error.clear();success=true;preferred=server;break;}
                            r.error="Niepoprawny JSON";
                        }
                        rb_heap::log(TAG,"HTTP failed cleanup");
                        ESP_LOGW(TAG,"[%s] %s",click?"CLICK":"SEARCH",r.error.c_str());
                        if(r.error.compare(0,6,"GUARD:")==0)break;
                        if(attempt+1<attempts){
                            gate.unlock();vTaskDelay(pdMS_TO_TICKS(250));
                            if(!acquire(gate,reason,false,fragmented)){r.error="GUARD: "+reason;break;}
                        }
                    }
                    if(!success){
                        // At most one downgrade after a normal stopped search
                        // hits fragmentation. Retry exactly the unconsumed raw
                        // offset; never relax the guard while live audio runs.
                        if(!fragmented&&!click&&!cancelled&&r.error.compare(0,6,"GUARD:")==0&&
                           stopped_profile_allowed()&&adaptive_batch()==10U&&!memory_guard(true)){
                            fragmented=true;batch_budget=12U;fill_budget=12000000LL;
                            ESP_LOGW(TAG,"[PROFILE] downgrade to stopped 10 records offset=%u",r.next_offset);
                            if(gate.owns_lock())gate.unlock();
                            vTaskDelay(pdMS_TO_TICKS(250));
                            if(acquire(gate,reason,false,true)){r.error.clear();continue;}
                            r.error="GUARD: "+reason;
                        }
                        if(completed_batches&&!cancelled){r.warning="Dalsze wyniki: "+r.error;r.error.clear();}
                        break;
                    }
                    ++completed_batches;++batch;
                    if(click||!r.has_next||r.stations.size()>=page_size)break;
                    // Release gate between batches. No new auxiliary request
                    // from this GUI while search pending. Never wait here:
                    // a busy gate or shrinking reserve yields a partial page.
                    if(batch<batch_budget){
                        gate.unlock();vTaskDelay(pdMS_TO_TICKS(250));
                        if(!gate.try_lock()){r.warning="Dalsze wyniki: HTTPS zajete";break;}
                    }
                }

            }
        }
        memlog("response freed");rb_heap::log(TAG,"response freed");
        if(gate.owns_lock())gate.unlock();
        if(cancelled)r.error="Anulowano";
        if(!r.warning.empty())ESP_LOGW(TAG,"[PARTIAL] %s next_offset=%u",r.warning.c_str(),r.next_offset);
        ESP_LOGI(TAG,"[%s DONE] raw=%u accepted=%u skipped=%u error=%s",click?"CLICK":"SEARCH",r.raw_count,static_cast<unsigned>(r.stations.size()),r.skipped,r.error.empty()?"none":r.error.c_str());
        r.stack_free=static_cast<unsigned>(uxTaskGetStackHighWaterMark(nullptr));
        if(!click){std::lock_guard<std::mutex> lock(result_mutex);if(!cancelled){result=std::move(r);ready=true;}}
    }
    const unsigned stack_free=(unsigned)uxTaskGetStackHighWaterMark(nullptr);
    ESP_LOGI(TAG,"[STACK] API high water mark=%u B (stack=%u B)",stack_free,(unsigned)worker_stack);
    if(stack_free<2048U)ESP_LOGW(TAG,"[STACK] API low reserve; inspect stack sizing before further testing");
    memlog(RB_API_PSRAM_STACK?"worker idle (PSRAM)":"worker before delete");
}
#if RB_API_PSRAM_STACK
// One dormant worker per boot, no permanent socket/TLS/JSON/job buffers.
// Keeping only its PSRAM stack and internal TCB avoids cross-core deletion
// and self-deletion hazards of a dynamically allocated external stack.
TaskHandle_t psram_task=nullptr;
StackType_t* psram_stack=nullptr;
StaticTask_t* psram_tcb=nullptr;
std::atomic<Job*> queued_job{nullptr};
void dispatch_psram_job(){
    if(Job* job=queued_job.exchange(nullptr)){
        process_job(job);
        active=false;
    }
}
void psram_work(void*){
    for(;;){
        ulTaskNotifyTake(pdTRUE,portMAX_DELAY);
        dispatch_psram_job();
    }
}
bool ensure_psram_worker(){
    if(psram_task)return true;
    auto* stack=static_cast<StackType_t*>(heap_caps_aligned_alloc(16,psram_worker_stack,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT));
    auto* tcb=static_cast<StaticTask_t*>(heap_caps_calloc(1,sizeof(StaticTask_t),MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT));
    if(!stack||!tcb){std::free(stack);std::free(tcb);ESP_LOGW(TAG,"[WORKER] PSRAM stack/TCB allocation failed");return false;}
    auto task=xTaskCreateStatic(psram_work,"rb_api",psram_worker_stack,nullptr,2,stack,tcb);
    if(!task){std::free(stack);std::free(tcb);ESP_LOGW(TAG,"[WORKER] PSRAM task creation failed");return false;}
    psram_stack=stack;psram_tcb=tcb;psram_task=task;
    ESP_LOGI(TAG,"[WORKER] stack=PSRAM bytes=%u tcb=INTERNAL bytes=%u persistent idle worker",(unsigned)psram_worker_stack,(unsigned)sizeof(StaticTask_t));
    memlog("PSRAM worker created");
    return true;
}
#else
void work(void* arg){
    process_job(arg);
    active=false;vTaskDelete(nullptr);
}
#endif
bool launch(JobPtr job){
    if(!job||active.load())return false;
    memlog("launch");
    // Admission of the task itself: avoid allocating a large internal stack
    // when the DMA-capable heap is already fragmented. PCM/network admission
    // is deferred to the worker, so a young session can become ready.
    if(const char* why=launch_status().reason){
        ESP_LOGW(TAG,"[LAUNCH BLOCK] %s; SDIO reserve protected",why);return false;
    }
    if(active.exchange(true))return false;
    cancelled=false;
    {std::lock_guard<std::mutex> lock(result_mutex);ready=false;result=Result{};}
#if RB_API_PSRAM_STACK
    if(!ensure_psram_worker()){active=false;return false;}
    queued_job.store(job.release());
    ESP_LOGI(TAG,"[WORKER] dispatch stack=PSRAM");
    xTaskNotifyGive(psram_task);
#else
    ESP_LOGI(TAG,"[WORKER] stack=INTERNAL bytes=%u; PSRAM stack requires external-task-stack and XIP config",(unsigned)worker_stack);
    Job* raw=job.release();
    if(xTaskCreate(work,"rb_api",worker_stack,raw,2,nullptr)!=pdPASS){JobDelete{}(raw);active=false;return false;}
#endif
    return true;
}
}
const char* launch_block_reason(){return launch_status().reason;}
std::string launch_block_detail(){
    const auto c=launch_status();
    if(!c.reason)return {};
    return std::string(c.reason)+": brakuje "+std::to_string(c.required-c.available)+" B ("+std::to_string(c.available)+"/"+std::to_string(c.required)+" B)";
}
bool search(const Query& q){if(!valid(q))return false;void* storage=heap_caps_malloc(sizeof(Job),MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);if(!storage)return false;JobPtr j(new(storage) Job);j->query=q;return launch(std::move(j));}
// Diagnostic build: no optional click traffic or task allocation.
bool report_click(const std::string&){return false;}
bool busy(){return active.load();}
void cancel(){cancelled=true;}
void clear(){cancel();std::lock_guard<std::mutex> lock(result_mutex);ready=false;result=Result{};}
bool poll(Result& out){if(active.load())return false;std::lock_guard<std::mutex> lock(result_mutex);if(!ready)return false;out=std::move(result);result=Result{};ready=false;return true;}
}
