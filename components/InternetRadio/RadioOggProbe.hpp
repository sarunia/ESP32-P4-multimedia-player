#pragma once
#include <cstdint>
#include <cstring>
#include <string>
#include <algorithm>
namespace radio_ogg {
enum class Codec { NeedMore, Invalid, Flac, Vorbis, Opus, Unknown };
inline Codec probe(const std::string& s) {
    if (s.size()<27) return Codec::NeedMore;
    const auto* p=reinterpret_cast<const uint8_t*>(s.data());
    if (memcmp(p,"OggS",4)||p[4]!=0||!(p[5]&2)||(p[5]&1)||!p[26]) return Codec::Invalid;
    size_t off=27+p[26];
    if(s.size()<off) return Codec::NeedMore;
    size_t packet=0;
    for(size_t j=0;j<p[26];++j){packet+=p[27+j];if(p[27+j]<255)break;}
    if(packet<8) return Codec::Unknown;
    if(s.size()<off+8) return Codec::NeedMore;
    p+=off;
    if(p[0]==0x7f&&!memcmp(p+1,"FLAC",4))return Codec::Flac;
    if(p[0]==1&&!memcmp(p+1,"vorbis",6))return Codec::Vorbis;
    if(!memcmp(p,"OpusHead",8))return Codec::Opus;
    return Codec::Unknown;
}
// Passive Ogg packet reader: leaves the original bytes intact for Espressif.
// Only comment packets are retained; oversized packets are skipped.
class Comments {
    uint8_t header[282]{};
    size_t have=0, need=27, seg=0, remaining=0;
    bool body=false, disabled=false, skip=false;
    std::string packet;
    uint32_t serial=0; bool serial_set=false;
    static uint32_t le(const uint8_t* p){return uint32_t(p[0])|(uint32_t(p[1])<<8)|(uint32_t(p[2])<<16)|(uint32_t(p[3])<<24);}
    template<class Callback> void finish(Callback cb){
        if(!skip){
            size_t off=0;
            if(packet.size()>=7&&packet[0]==3&&packet.compare(1,6,"vorbis")==0)off=7;
            else if(packet.compare(0,8,"OpusTags")==0)off=8;
            if(off){
                size_t pos=off;
                auto num=[&](uint32_t& v){if(packet.size()-pos<4)return false;v=le(reinterpret_cast<const uint8_t*>(packet.data()+pos));pos+=4;return true;};
                uint32_t vendor=0,count=0;
                if(num(vendor)&&vendor<=packet.size()-pos){pos+=vendor;
                    if(num(count)&&count<=(packet.size()-pos)/4){
                        std::string artist,title; bool valid=true;
                        for(uint32_t j=0;j<count;++j){uint32_t len=0;if(!num(len)||len>packet.size()-pos){valid=false;break;}
                            auto eq=packet.find('=',pos);
                            if(eq!=std::string::npos&&eq<pos+len&&len<=1024){auto key=packet.substr(pos,eq-pos);for(char& c:key)if(c>='a'&&c<='z')c-=32;
                                if(key=="ARTIST")artist=packet.substr(eq+1,pos+len-eq-1);
                                if(key=="TITLE")title=packet.substr(eq+1,pos+len-eq-1);
                            }pos+=len;
                        }
                        if(valid&&(!artist.empty()||!title.empty()))cb(artist,title);
                    }
                }
            }
        }
        packet.clear();skip=false;
    }
public:
    template<class Callback> void feed(const uint8_t* p,size_t n,Callback cb){
        while(n&&!disabled){
            if(!body){
                size_t k=std::min(n,need-have);memcpy(header+have,p,k);have+=k;p+=k;n-=k;
                if(have<need)continue;
                if(need==27){if(memcmp(header,"OggS",4)||header[4]!=0){disabled=true;return;}need=27+header[26];if(have<need)continue;}
                uint32_t s=le(header+14);
                if(!serial_set||s!=serial){packet.clear();skip=(header[5]&1)!=0;serial=s;serial_set=true;}
                else if(!(header[5]&1)){packet.clear();skip=false;}
                seg=0;body=true;remaining=header[26]?header[27]:0;
                if(!header[26]){body=false;have=0;need=27;}
            }
            while(body){
                size_t k=std::min(n,remaining);
                if(k&&!skip){
                    if(packet.size()+k>32768){packet.clear();skip=true;}
                    else {packet.append(reinterpret_cast<const char*>(p),k);
                        if(packet.size()>=8&&!(packet[0]==3&&packet.compare(1,6,"vorbis")==0)&&packet.compare(0,8,"OpusTags")!=0){packet.clear();skip=true;}}
                }
                p+=k;n-=k;remaining-=k;
                if(remaining)break;
                if(header[27+seg]<255)finish(cb);
                if(++seg==header[26]){body=false;have=0;need=27;break;}
                remaining=header[27+seg];
            }
        }
    }
};
}
