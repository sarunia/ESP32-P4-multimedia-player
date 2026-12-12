#pragma once
#include "OpenFmEngine.hpp"
#include "esp_heap_caps.h"
#include "sdkconfig.h"
#include "esp_timer.h"
#include <mutex>
namespace openfm_artwork_guard {
inline std::mutex& auxiliary_mutex(){static std::mutex m;return m;}
inline const char* mode(){return "HLS guard";}
inline const char* blocked(bool, size_t extra=0){
#if defined(CONFIG_MBEDTLS_HARDWARE_AES) && CONFIG_MBEDTLS_HARDWARE_AES
 return "hardware AES";
#endif
#if !defined(CONFIG_MBEDTLS_EXTERNAL_MEM_ALLOC) || !CONFIG_MBEDTLS_EXTERNAL_MEM_ALLOC
 return "TLS PSRAM disabled";
#endif
 const auto d=openfm_engine::diagnostics();
 if(openfm_engine::state()!=openfm_engine::State::PLAYING || !d.first_pcm_us)return "PCM output not ready";
 if(esp_timer_get_time()-d.first_pcm_us<3000000)return "session younger than 3 s";
 if(d.queue_count<2 || d.queue_count!=openfm_engine::buffered_segments() || d.queue_unknown || d.queue_ms<8000)return "audio reserve too low";
 if(d.http_busy)return "auxiliary HTTPS busy";
 const auto ram=MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT, dma=MALLOC_CAP_INTERNAL|MALLOC_CAP_DMA;
 if(heap_caps_get_free_size(ram)<64*1024+extra || heap_caps_get_largest_free_block(ram)<16*1024+extra)return "internal memory";
 if(heap_caps_get_free_size(dma)<32*1024+extra || heap_caps_get_largest_free_block(dma)<16*1024)return "DMA memory";
 return nullptr;
}
}
