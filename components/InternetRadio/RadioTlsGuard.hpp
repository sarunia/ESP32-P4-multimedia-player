#pragma once
#include "RadioEngine.hpp"
#include "RadioPcmPolicy.hpp"
#include "esp_heap_caps.h"
#include "sdkconfig.h"
#include <mutex>
namespace radio_tls_guard {
// Shared only by auxiliary requests; never lock the live audio connection.
inline std::mutex& auxiliary_mutex(){static std::mutex m;return m;}
inline const char* mode(){
#if defined(CONFIG_MBEDTLS_HARDWARE_AES) && CONFIG_MBEDTLS_HARDWARE_AES
    return "hardware AES";
#else
    return "software AES";
#endif
}
// Artwork-only experimental floor; weather/calendar retain 24 KiB.
inline const char* blocked(bool artwork, size_t reserve=0){
    const auto i=radio_engine::info();
    if(radio_engine::running()){
#if defined(CONFIG_MBEDTLS_HARDWARE_AES) && CONFIG_MBEDTLS_HARDWARE_AES
        if(i.url.compare(0,8,"https://")==0)return "hardware AES with HTTPS stream";
#endif
        if(i.session_seconds<3)return "session younger than 3 s";
        if(artwork){
            if(!i.pcm_output_ready)return "PCM output not ready";
            const uint32_t bitrate=i.bitrate>i.declared_bitrate?i.bitrate:i.declared_bitrate;
            if(!radio_pcm_policy::artwork_reserve_ok(i.pcm_buffer_ms,i.buffer_bytes,i.buffer_capacity,bitrate))
                return "audio reserve too low";
        }else if(!i.buffer_capacity||i.buffer_bytes<i.buffer_capacity/4)return "network buffer below 25%";
    }else if(artwork)return "audio not running";
    const auto ram=MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT;
    const auto dma=MALLOC_CAP_INTERNAL|MALLOC_CAP_DMA;
    if(heap_caps_get_free_size(ram)<48*1024+reserve)return "internal free";
    if(heap_caps_get_largest_free_block(ram)<16*1024)return "internal largest";
    if(heap_caps_get_free_size(dma)<(artwork?20U:24U)*1024+reserve)return "DMA free";
    if(heap_caps_get_largest_free_block(dma)<8*1024)return "DMA largest";
    return nullptr;
}
inline bool permitted(bool artwork){return blocked(artwork)==nullptr;}
}
