#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
namespace rb_meter {
struct Levels { uint32_t rms[2]{},peak[2]{},frames=0,window_peak[2]{}; };
// Same three 50-ms bins as OpenFM FIX4. Samples are stereo PCM16.
class Window {
    struct Bin {uint64_t energy[2]{};uint32_t peak[2]{},frames=0;};
    Bin bins_[3]{},current_{}; unsigned next_=0; uint32_t target_=0;
public:
    void reset(uint32_t rate){*this=Window{};target_=rate?std::max<uint32_t>(1U,rate/20U):0;}
    bool add(int16_t l,int16_t r,uint32_t* chunk_peak=nullptr){
        if(!target_)return false;
        const uint32_t a[2]={uint32_t(l<0?-int32_t(l):l),uint32_t(r<0?-int32_t(r):r)};
        for(unsigned c=0;c<2;++c){current_.energy[c]+=uint64_t(a[c])*a[c];current_.peak[c]=std::max(current_.peak[c],a[c]);if(chunk_peak)chunk_peak[c]=std::max(chunk_peak[c],a[c]);}
        if(++current_.frames<target_)return false;
        bins_[next_]=current_;next_=(next_+1)%3;current_=Bin{};return true;
    }
    Levels snapshot()const{
        Levels o{};uint64_t e[2]{};
        for(const auto& b:bins_){o.frames+=b.frames;for(unsigned c=0;c<2;++c){e[c]+=b.energy[c];o.peak[c]=std::max(o.peak[c],b.peak[c]);}}
        if(o.frames)for(unsigned c=0;c<2;++c)o.rms[c]=uint32_t(std::sqrt(double(e[c])/o.frames)+0.5);
        return o;
    }
};
inline float db(uint32_t a){return a?std::max(-40.0f,std::min(10.0f,20.0f*std::log10(a/32768.0f)+10.0f)):-40.0f;}
inline int segments(float d){return std::max(0,std::min(40,int(std::ceil((d+40.0f)*40/50.0f))));}
void set_rate(uint32_t rate);
Levels read(bool drain=false);
}
