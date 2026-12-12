#pragma once
#include <vector>
#include <string>
#include <cstdint>
#include <cstddef>
#include <utility>
namespace radio_favorites {
constexpr size_t limit=99, name_limit=512, url_limit=4096, blob_limit=128*1024;
template<class Station> bool encode(const std::vector<Station>& list,std::vector<uint8_t>& out){
    if(list.size()>limit)return false;
    out={'F','A','V',1,static_cast<uint8_t>(list.size())};
    for(const auto& s:list){
        if(s.name.empty()||s.name.size()>name_limit||s.url.empty()||s.url.size()>url_limit)return false;
        if(out.size()+4+s.name.size()+s.url.size()>blob_limit)return false;
        if(s.url.compare(0,7,"http://")&&s.url.compare(0,8,"https://"))return false;
        for(const auto* p:{&s.name,&s.url}){
            auto n=p->size();out.push_back(static_cast<uint8_t>(n));out.push_back(static_cast<uint8_t>(n>>8));out.insert(out.end(),p->begin(),p->end());
        }
    }
    return true;
}
template<class Station> bool decode(const std::vector<uint8_t>& in,std::vector<Station>& out){
    if(in.size()>blob_limit||in.size()<5||in[0]!='F'||in[1]!='A'||in[2]!='V'||in[3]!=1||in[4]>limit)return false;
    std::vector<Station> result;size_t pos=5;
    for(size_t i=0;i<in[4];++i){
        Station s;
        for(auto* p:{&s.name,&s.url}){
            if(in.size()-pos<2)return false;
            const size_t n=size_t(in[pos])|(size_t(in[pos+1])<<8);pos+=2;
            if(!n||n>(p==&s.name?name_limit:url_limit)||n>in.size()-pos)return false;
            p->assign(reinterpret_cast<const char*>(in.data()+pos),n);pos+=n;
            if(p->find('\0')!=std::string::npos)return false;
        }
        if(s.url.compare(0,7,"http://")&&s.url.compare(0,8,"https://"))return false;
        for(const auto& old:result)if(old.url==s.url)return false;
        result.push_back(std::move(s));
    }
    if(pos!=in.size())return false;
    out.swap(result);return true;
}
}
