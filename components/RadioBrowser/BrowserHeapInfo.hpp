#pragma once
#include "esp_heap_caps.h"
#include "esp_log.h"
namespace rb_heap {
inline void log(const char* tag,const char* stage){
    (void)tag;
    const uint32_t caps[]={MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT,MALLOC_CAP_INTERNAL|MALLOC_CAP_DMA};
    for(unsigned i=0;i<2;++i){multi_heap_info_t h{};heap_caps_get_info(&h,caps[i]);
        ESP_LOGI(tag,"[HEAP] %s %s free=%u allocated=%u largest=%u min=%u blocks_used=%u blocks_free=%u",stage,i?"DMA":"RAM",(unsigned)h.total_free_bytes,(unsigned)h.total_allocated_bytes,(unsigned)h.largest_free_block,(unsigned)h.minimum_free_bytes,(unsigned)h.allocated_blocks,(unsigned)h.free_blocks);}
}
}
