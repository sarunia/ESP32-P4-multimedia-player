#pragma once
#include "sdkconfig.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include <cstdlib>
#if defined(CONFIG_HEAP_TRACING_STANDALONE) && CONFIG_HEAP_TRACING_STANDALONE
#include "esp_heap_trace.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#endif
namespace rb_trace {
// One trace per boot, only when audio is stopped. Trace is system-wide.
inline bool attempted=false;
class Window {
#if defined(CONFIG_HEAP_TRACING_STANDALONE) && CONFIG_HEAP_TRACING_STANDALONE
    heap_trace_record_t* records=nullptr;
    bool started=false;
#endif
public:
    explicit Window(bool eligible){
        if(!eligible||attempted)return;
        attempted=true;
#if defined(CONFIG_HEAP_TRACING_STANDALONE) && CONFIG_HEAP_TRACING_STANDALONE
        constexpr size_t count=512;
        records=static_cast<heap_trace_record_t*>(heap_caps_calloc(count,sizeof(heap_trace_record_t),MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT));
        if(!records){ESP_LOGW("RB_TRACE","PSRAM allocation failed");return;}
        if(heap_trace_init_standalone(records,count)!=ESP_OK){std::free(records);records=nullptr;return;}
        started=heap_trace_start(HEAP_TRACE_LEAKS)==ESP_OK;
        ESP_LOGI("RB_TRACE","BEGIN started=%d records=%u PSRAM; ISR allocations not recorded",int(started),(unsigned)count);
#else
        ESP_LOGI("RB_TRACE","disabled: enable standalone heap tracing in menuconfig");
#endif
    }
    Window(const Window&)=delete;
    Window& operator=(const Window&)=delete;
    ~Window(){
#if defined(CONFIG_HEAP_TRACING_STANDALONE) && CONFIG_HEAP_TRACING_STANDALONE
        if(!records)return;
        if(started){
            // Observe frees for 250 ms without collecting new allocations.
            heap_trace_alloc_pause();vTaskDelay(pdMS_TO_TICKS(250));
            if(heap_trace_stop()!=ESP_OK){ESP_LOGW("RB_TRACE","stop failed; retaining buffer");return;}
            heap_trace_dump_caps(MALLOC_CAP_INTERNAL);ESP_LOGI("RB_TRACE","END; live allocations are not proof of leaks");
        }
        if(heap_trace_init_standalone(nullptr,0)==ESP_OK)std::free(records);
#endif
    }
};
}
