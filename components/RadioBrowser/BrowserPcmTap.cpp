#include "BrowserLevelMeter.hpp"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/stream_buffer.h"
#include "esp_timer.h"
#include <atomic>
#include <cstring>
namespace {
// Single producer: inet_radio_i2s. GUI sets rate and reads a bounded snapshot.
// Zero rate disables the tap; other applications use the original receive.
std::atomic<uint32_t> rate{0},generation{1};
portMUX_TYPE snapshot_lock=portMUX_INITIALIZER_UNLOCKED;
rb_meter::Levels published{};
uint32_t pending_peak[2]{};
uint32_t published_generation=0;
int64_t published_at=0;
rb_meter::Window window;
uint32_t producer_generation=0;
}
namespace rb_meter {
void set_rate(uint32_t hz){
    if(rate.load(std::memory_order_relaxed)==hz)return;
    rate.store(0,std::memory_order_release);
    generation.fetch_add(1,std::memory_order_acq_rel);
    portENTER_CRITICAL(&snapshot_lock);published={};pending_peak[0]=pending_peak[1]=0;published_generation=0;published_at=0;portEXIT_CRITICAL(&snapshot_lock);
    rate.store(hz,std::memory_order_release);
}
Levels read(bool drain){
    Levels o{}; const auto now=esp_timer_get_time();
    portENTER_CRITICAL(&snapshot_lock);
    if(published_generation==generation.load(std::memory_order_relaxed)&&published_at&&now-published_at<300000){o=published;o.window_peak[0]=o.peak[0];o.window_peak[1]=o.peak[1];if(drain){o.peak[0]=pending_peak[0];o.peak[1]=pending_peak[1];pending_peak[0]=pending_peak[1]=0;}}
    portEXIT_CRITICAL(&snapshot_lock);return o;
}
}
extern "C" size_t __real_xStreamBufferReceive(StreamBufferHandle_t,void*,size_t,TickType_t);
extern "C" size_t __wrap_xStreamBufferReceive(StreamBufferHandle_t b,void* data,size_t len,TickType_t wait){
    const size_t n=__real_xStreamBufferReceive(b,data,len,wait);
    const uint32_t g=generation.load(std::memory_order_acquire);
    const uint32_t hz=rate.load(std::memory_order_acquire);
    // The existing InternetRadio engine reads exactly 512-byte PCM chunks in
    // this dedicated task, before mute/volume gain. Never inspect other tasks.
    if(!hz||!n||len!=512||n%4||std::strcmp(pcTaskGetName(nullptr),"inet_radio_i2s")!=0)return n;
    if(g!=producer_generation){window.reset(hz);producer_generation=g;}
    const auto* samples=static_cast<const int16_t*>(data);
    bool ready=false;uint32_t peaks[2]{};
    for(size_t j=0;j<n/2;j+=2){if(window.add(samples[j],samples[j+1],peaks))ready=true;}
    const auto v=ready?window.snapshot():rb_meter::Levels{};const auto now=ready?esp_timer_get_time():0;
    portENTER_CRITICAL(&snapshot_lock);
    if(g==generation.load(std::memory_order_relaxed)){for(unsigned c=0;c<2;++c)pending_peak[c]=std::max(pending_peak[c],peaks[c]);if(ready){published=v;published_generation=g;published_at=now;}}
    portEXIT_CRITICAL(&snapshot_lock);
    return n;
}
