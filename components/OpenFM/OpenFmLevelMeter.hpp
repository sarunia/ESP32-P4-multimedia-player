#pragma once
#include <cstdint>
#include <algorithm>
#include <cmath>

namespace openfm_engine {
struct LevelInfo {
    uint32_t rms[2]{};          // amplitude, full scale = 32768
    uint32_t peak[2]{};         // peak since last GUI read
    uint32_t window_peak[2]{};  // peak in same window as RMS (crest factor)
    uint32_t frames=0;
};
// Audio-task-only accumulator: three exact 50 ms sample windows.
// Integer energy accumulation; no allocation or logarithms per sample.
class LevelWindow {
    struct Bin { uint64_t energy[2]{}; uint32_t peak[2]{}; uint32_t frames=0; };
    static constexpr unsigned WINDOW_BINS=3;
    Bin bins_[WINDOW_BINS]{}, current_{};
    unsigned next_=0;
    uint32_t target_=0;
public:
    void reset(uint32_t rate=0) { *this=LevelWindow{}; target_=rate?std::max<uint32_t>(1,rate/20):0; }
    bool add(uint32_t l,uint32_t r) {
        if(!target_) return false;
        const uint32_t a[2]={l,r};
        for(unsigned c=0;c<2;++c){current_.energy[c]+=uint64_t(a[c])*a[c];current_.peak[c]=std::max(current_.peak[c],a[c]);}
        if(++current_.frames>=target_){bins_[next_]=current_;next_=(next_+1)%WINDOW_BINS;current_=Bin{};return true;}
        return false;
    }
    LevelInfo snapshot() const {
        LevelInfo out{}; uint64_t energy[2]{};
        for(const auto &b:bins_){out.frames+=b.frames;for(unsigned c=0;c<2;++c){energy[c]+=b.energy[c];out.window_peak[c]=std::max(out.window_peak[c],b.peak[c]);}}
        if(out.frames)for(unsigned c=0;c<2;++c)out.rms[c]=static_cast<uint32_t>(std::sqrt(double(energy[c])/out.frames)+0.5);
        return out;
    }
};
inline double level_dbfs(uint32_t amplitude){return amplitude?20.0*std::log10(double(amplitude)/32768.0):-INFINITY;}
}
