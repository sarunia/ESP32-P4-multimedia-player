#pragma once
#include "sdkconfig.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include <atomic>
#include <cstdlib>
#if defined(CONFIG_FREERTOS_TASK_CREATE_ALLOW_EXT_MEM) && CONFIG_FREERTOS_TASK_CREATE_ALLOW_EXT_MEM && defined(configSUPPORT_STATIC_ALLOCATION) && configSUPPORT_STATIC_ALLOCATION && ((defined(CONFIG_SPIRAM_XIP_FROM_PSRAM) && CONFIG_SPIRAM_XIP_FROM_PSRAM) || (defined(CONFIG_SPIRAM_FETCH_INSTRUCTIONS) && CONFIG_SPIRAM_FETCH_INSTRUCTIONS && defined(CONFIG_SPIRAM_RODATA) && CONFIG_SPIRAM_RODATA))
#define RADIO_EXTERNAL_STACKS 1
#else
#define RADIO_EXTERNAL_STACKS 0
#endif
#if RADIO_EXTERNAL_STACKS
namespace radio_external {
// Single producer per slot; ensure/submit serialized by owning subsystem.
// Permanent task, stack and TCB, never delete an executing external stack.
// The callback owns its job. A callback signalling completion must not access
// that job afterwards: the next job may already have been submitted.
class Worker {
    using Fn=void(*)(void*);
    TaskHandle_t handle_=nullptr;
    StackType_t* stack_=nullptr;
    StaticTask_t* tcb_=nullptr;
    Fn fn_=nullptr;
    std::atomic<void*> pending_{nullptr};
    static void loop(void* p){
        auto& self=*static_cast<Worker*>(p);
        for(;;){ulTaskNotifyTake(pdTRUE,portMAX_DELAY);self.dispatch();}
    }
public:
    Worker()=default;
    Worker(const Worker&)=delete;
    Worker& operator=(const Worker&)=delete;
    bool ensure(const char* name,size_t bytes,unsigned priority,Fn fn){
        if(handle_)return fn_==fn;
        auto* stack=static_cast<StackType_t*>(heap_caps_aligned_alloc(16,bytes,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT));
        auto* tcb=static_cast<StaticTask_t*>(heap_caps_calloc(1,sizeof(StaticTask_t),MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT));
        if(!stack||!tcb){std::free(stack);std::free(tcb);return false;}
        fn_=fn;
        auto h=xTaskCreateStatic(loop,name,bytes,this,priority,stack,tcb);
        if(!h){std::free(stack);std::free(tcb);fn_=nullptr;return false;}
        stack_=stack;tcb_=tcb;handle_=h;
        ESP_LOGI("RADIO_PSRAM","[WORKER] %s stack=PSRAM bytes=%u tcb=INTERNAL bytes=%u",name,(unsigned)bytes,(unsigned)sizeof(StaticTask_t));
        return true;
    }
    bool submit(void* job){
        if(!handle_||!job)return false;
        void* expected=nullptr;
        if(!pending_.compare_exchange_strong(expected,job))return false;
        xTaskNotifyGive(handle_);return true;
    }
    void dispatch(){if(auto* p=pending_.exchange(nullptr))fn_(p);}
    bool ready()const{return handle_!=nullptr;}
};
}
#endif
