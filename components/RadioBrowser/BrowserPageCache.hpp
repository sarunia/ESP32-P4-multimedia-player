#pragma once
#include "BrowserTypes.hpp"
#include "esp_heap_caps.h"
#include <cstdlib>
#include <cstring>
#include <memory>
namespace browser_api {
// Temporary rollback copy, not a second live catalog. Allocate explicitly in
// PSRAM; never serialize via a second ordinary vector of station strings.
class PageCache {
    std::unique_ptr<uint8_t,decltype(&std::free)> data_{nullptr,std::free};
    size_t bytes_=0;
public:
    void clear(){data_.reset();bytes_=0;}
    size_t bytes() const{return bytes_;}
    bool save(const std::vector<Station>& rows){
        clear();if(rows.empty())return true;
        if(rows.size()>page_size)return false;
        size_t n=1;
        for(const auto& s:rows){
            n+=2;
            for(const auto* f:{&s.name,&s.url,&s.uuid,&s.country,&s.codec,&s.alternate_url}){
                if(f->size()>4096)return false;
                n+=2+f->size();
            }
        }
        if(n>1024*1024)return false;
        data_.reset(static_cast<uint8_t*>(heap_caps_malloc(n,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT)));
        if(!data_)return false;
        auto* p=data_.get();*p++=static_cast<uint8_t>(rows.size());
        auto put16=[&](size_t v){*p++=static_cast<uint8_t>(v);*p++=static_cast<uint8_t>(v>>8);};
        for(const auto& s:rows){
            put16(s.bitrate);
            for(const auto* f:{&s.name,&s.url,&s.uuid,&s.country,&s.codec,&s.alternate_url}){
                put16(f->size());std::memcpy(p,f->data(),f->size());p+=f->size();
            }
        }
        bytes_=n;return true;
    }
    bool load(std::vector<Station>& rows) const {
        if(!data_)return false;
        const uint8_t* p=data_.get();const unsigned n=*p++;
        auto get16=[&](){unsigned v=unsigned(p[0])|(unsigned(p[1])<<8);p+=2;return v;};
        std::vector<Station> restored;restored.reserve(n);
        for(unsigned j=0;j<n;++j){Station s;s.bitrate=get16();
            for(auto* f:{&s.name,&s.url,&s.uuid,&s.country,&s.codec,&s.alternate_url}){const auto len=get16();f->assign(reinterpret_cast<const char*>(p),len);p+=len;}
            restored.push_back(std::move(s));
        }
        rows.swap(restored);return true;
    }
    void restore(std::vector<Station>& rows){if(load(rows))clear();}
};
}
