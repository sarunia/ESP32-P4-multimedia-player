#pragma once
#include "BrowserTypes.hpp"
#include <cstdint>
#include <utility>
namespace browser_favorites {
using browser_api::Station;
constexpr size_t limit=99, blob_limit=128*1024;
inline bool valid(const Station& s){return browser_api::uuid_valid(s.uuid)&&browser_api::url_valid(s.url)&&browser_api::text_valid(s.name,512,false)&&browser_api::country_valid(s.country)&&browser_api::text_valid(s.codec,20)&&s.bitrate<=10000;}
inline bool encode(const std::vector<Station>& list,std::vector<uint8_t>& out){
    if(list.size()>limit)return false;
    std::vector<uint8_t> v={'R','B','F',1,static_cast<uint8_t>(list.size())};
    for(size_t j=0;j<list.size();++j){const auto& s=list[j];if(!valid(s))return false;
        for(size_t i=0;i<j;++i)if(browser_api::same(s,list[i]))return false;
        for(const auto* p:{&s.name,&s.url,&s.uuid,&s.country,&s.codec}){
            auto n=p->size();if(v.size()+2+n+2>blob_limit)return false;
            v.push_back(static_cast<uint8_t>(n));v.push_back(static_cast<uint8_t>(n>>8));v.insert(v.end(),p->begin(),p->end());
        }
        v.push_back(static_cast<uint8_t>(s.bitrate));v.push_back(static_cast<uint8_t>(s.bitrate>>8));
    }
    out.swap(v);return true;
}
inline bool decode(const std::vector<uint8_t>& in,std::vector<Station>& out){
    if(in.size()<5||in.size()>blob_limit||in[0]!='R'||in[1]!='B'||in[2]!='F'||in[3]!=1||in[4]>limit)return false;
    size_t p=5;std::vector<Station> v;
    for(size_t i=0;i<in[4];++i){Station s;
        for(auto* f:{&s.name,&s.url,&s.uuid,&s.country,&s.codec}){
            if(in.size()-p<2)return false;
            const size_t n=size_t(in[p])|(size_t(in[p+1])<<8);p+=2;
            if(n>in.size()-p||n>4096)return false;
            f->assign(reinterpret_cast<const char*>(in.data()+p),n);p+=n;
        }
        if(in.size()-p<2)return false;
        s.bitrate=unsigned(in[p])|(unsigned(in[p+1])<<8);p+=2;
        if(!valid(s))return false;
        for(const auto& old:v)if(browser_api::same(s,old))return false;
        v.push_back(std::move(s));
    }
    if(p!=in.size())return false;
    out.swap(v);return true;
}
}
