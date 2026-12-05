#include "SDMetadata.hpp"
#include "SDFileCatalog.hpp"
#include <cstdio>
#include <cstring>
#include <vector>
#include <algorithm>
#include <cctype>
namespace sd_meta {
static uint32_t be(const unsigned char*p){return (uint32_t(p[0])<<24)|(uint32_t(p[1])<<16)|(uint32_t(p[2])<<8)|p[3];}
static uint32_t le(const unsigned char*p){return uint32_t(p[0])|(uint32_t(p[1])<<8)|(uint32_t(p[2])<<16)|(uint32_t(p[3])<<24);}
static uint32_t syncsafe(const unsigned char*p){return (uint32_t(p[0]&127)<<21)|(uint32_t(p[1]&127)<<14)|(uint32_t(p[2]&127)<<7)|(p[3]&127);}
static void utf(std::string&s,unsigned c){if(c<32)return;if(c<128)s+=char(c);else if(c<2048){s+=char(192|(c>>6));s+=char(128|(c&63));}else if(c<65536){s+=char(224|(c>>12));s+=char(128|((c>>6)&63));s+=char(128|(c&63));}else if(c<=0x10ffff){s+=char(240|(c>>18));s+=char(128|((c>>12)&63));s+=char(128|((c>>6)&63));s+=char(128|(c&63));}}
static std::string text(const unsigned char*p,size_t n,int enc){std::string s;if(enc==3){for(size_t i=0;i<n&&p[i];++i)if(p[i]>=32)s+=char(p[i]);}else if(enc==0){for(size_t i=0;i<n&&p[i];++i)utf(s,p[i]);}else if(enc==1||enc==2){bool little=false;size_t i=0;if(enc==1&&n>=2){if(p[0]==255&&p[1]==254){little=true;i=2;}else if(p[0]==254&&p[1]==255)i=2;}auto word=[&](size_t k){return little?unsigned(p[k])|(unsigned(p[k+1])<<8):(unsigned(p[k])<<8)|p[k+1];};for(;i+1<n;i+=2){unsigned c=word(i);if(!c)break;if(c>=0xd800&&c<=0xdbff&&i+3<n){unsigned d=word(i+2);if(d>=0xdc00&&d<=0xdfff){c=0x10000+((c-0xd800)<<10)+(d-0xdc00);i+=2;}}if(c<0xd800||c>0xdfff)utf(s,c);}}while(!s.empty()&&s.back()==' ')s.pop_back();return s;}
static void assign(Tags&t,const std::string&k,const std::string&v){if(v.empty())return;if(k=="TLEN"){uint64_t n=0;for(char c:v){if(c<'0'||c>'9'||n>864000000ULL)return;n=n*10+(c-'0');}if(n<=864000000ULL)t.duration_ms=n;return;}if(k=="TPE1"||k=="ARTIST")t.artist=v;else if(k=="TIT2"||k=="TITLE")t.title=v;else if(k=="TALB"||k=="ALBUM")t.album=v;else if(k=="TYER"||k=="TDRC"||k=="DATE"||k=="YEAR")t.year=v;}
// Inspect at most 64 frames; use Xing/Info/VBRI when available.
static uint64_t frame_duration(FILE *f, uint64_t begin, uint64_t end, bool mp3)
{
    unsigned char cache[4096];
    uint64_t base=0; size_t have=0;
    auto get=[&](uint64_t pos,unsigned char *h,size_t n)->bool {
        if(pos>end || n>end-pos)return false;
        if(!have||pos<base||pos-base>have||n>have-(pos-base)){
            if(fseek(f,static_cast<long>(pos),SEEK_SET))return false;
            base=pos;have=fread(cache,1,sizeof(cache),f);
        }
        if(n>have-(pos-base))return false;
        memcpy(h,cache+(pos-base),n);return true;
    };
    uint64_t pos=begin, micros=0, first=begin; unsigned frames=0;
    while(pos<end && frames<64){
        unsigned char h[7]{}; unsigned hz=0,samples=0,len=0;
        if(!get(pos,h,mp3?4:7))break;
        if(mp3){
            unsigned v=(h[1]>>3)&3, layer=(h[1]>>1)&3, bi=h[2]>>4, si=(h[2]>>2)&3;
            static const unsigned rates[]={44100,48000,32000};
            static const unsigned br1[]={0,32,40,48,56,64,80,96,112,128,160,192,224,256,320,0};
            static const unsigned br2[]={0,8,16,24,32,40,48,56,64,80,96,112,128,144,160,0};
            if(h[0]==255&&(h[1]&224)==224&&v!=1&&layer==1&&si<3&&bi>0&&bi<15){
                hz=rates[si]/(v==3?1:v==2?2:4);samples=v==3?1152:576;
                len=(v==3?144000:72000)*(v==3?br1[bi]:br2[bi])/hz+((h[2]>>1)&1);
            }
        }else{
            static const unsigned rates[]={96000,88200,64000,48000,44100,32000,24000,22050,16000,12000,11025,8000,7350};
            unsigned si=(h[2]>>2)&15;
            if(h[0]==255&&(h[1]&246)==240&&si<13){hz=rates[si];samples=1024*((h[6]&3)+1);len=((h[3]&3)<<11)|(h[4]<<3)|(h[5]>>5);}
        }
        if(!hz||len<(mp3?4U:7U)||len>end-pos){
            if(!frames&&pos-begin<4096){++pos;continue;}
            // Do not report a misleading duration from a partial scan.
            if(end-pos<=16&&frames)break;
            return 0;
        }
        if (!frames) {
            first=pos;
            if (mp3) {
                const unsigned version=(h[1]>>3)&3;
                const bool mono=(h[3]>>6)==3;
                const unsigned side=version==3?(mono?17:32):(mono?9:17);
                const unsigned offset=4+((h[1]&1)?0:2)+side;
                unsigned char x[18]{};
                if (offset+12<=len && get(pos+offset,x,12) &&
                    (!memcmp(x,"Xing",4)||!memcmp(x,"Info",4)) && (be(x+4)&1) && be(x+8))
                    return uint64_t(be(x+8))*samples*1000/hz;
                if (36+18<=len && get(pos+36,x,18) && !memcmp(x,"VBRI",4) && be(x+14))
                    return uint64_t(be(x+14))*samples*1000/hz;
            }
        }
        micros+=uint64_t(samples)*1000000ULL/hz;pos+=len;++frames;
    }
    if (!frames || pos<=first) return 0;
    if (end-pos<=16) return micros/1000;
    // Estimate duration from the initial sample for streams without a frame count.
    return uint64_t((static_cast<double>(end-first)/(pos-first))*micros/1000.0);
}
Tags read(const std::string &path){Tags t;FILE*f=fopen(path.c_str(),"rb");if(!f)return t;fseek(f,0,SEEK_END);long end=ftell(f);if(end<0){fclose(f);return t;}t.audio_end=end;rewind(f);unsigned char h[10]{};auto ext=sd_catalog::extension(path);
 if(fread(h,1,10,f)==10&&!memcmp(h,"ID3",3)){uint32_t size=syncsafe(h+6);if(uint64_t(size)+10<=t.audio_end){t.audio_offset=size+10;if(h[3]==4&&(h[5]&16)&&t.audio_offset+10<=t.audio_end)t.audio_offset+=10;if((h[3]==3||h[3]==4)&&!(h[5]&0xc0)){uint32_t pos=0;while(pos+10<=size){unsigned char fr[10];if(fread(fr,1,10,f)!=10||!fr[0])break;uint32_t n=h[3]==4?syncsafe(fr+4):be(fr+4);pos+=10;if(!n||n>size-pos)break;std::string key((char*)fr,4);if(fr[0]=='T'&&n<=8192&&fr[9]==0){std::vector<unsigned char>b(n);if(fread(b.data(),1,n,f)!=n)break;assign(t,key,text(b.data()+1,n-1,b[0]));}else if(fseek(f,n,SEEK_CUR))break;pos+=n;}}}}
 if(ext=="mp3"&&end>=128){unsigned char b[128];if(!fseek(f,-128,SEEK_END)&&fread(b,1,128,f)==128&&!memcmp(b,"TAG",3)){t.audio_end-=128;if(t.title.empty())t.title=text(b+3,30,0);if(t.artist.empty())t.artist=text(b+33,30,0);if(t.album.empty())t.album=text(b+63,30,0);if(t.year.empty())t.year=text(b+93,4,0);}}
 if(ext=="flac"){fseek(f,t.audio_offset,SEEK_SET);unsigned char b[4];if(fread(b,1,4,f)==4&&!memcmp(b,"fLaC",4)){for(unsigned block=0;block<128;++block){if(fread(b,1,4,f)!=4)break;bool last=b[0]&128;unsigned type=b[0]&127;uint32_t n=(uint32_t(b[1])<<16)|(uint32_t(b[2])<<8)|b[3];long pos=ftell(f);if(pos<0||uint64_t(pos)+n>t.audio_end)break;if(type==0&&n>=34){unsigned char q[34];if(fread(q,1,34,f)==34){uint32_t rate=(uint32_t(q[10])<<12)|(uint32_t(q[11])<<4)|(q[12]>>4);uint64_t samples=(uint64_t(q[13]&15)<<32)|be(q+14);if(rate)t.duration_ms=samples*1000/rate;}}else if(type==4&&n<=262144){std::vector<unsigned char>v(n);if(fread(v.data(),1,n,f)==n&&n>=8){size_t i=4;uint32_t vendor=le(v.data());if(vendor<=n-i&&n-i-vendor>=4){i+=vendor;uint32_t count=le(v.data()+i);i+=4;for(uint32_t k=0;k<count&&i+4<=n;++k){uint32_t z=le(v.data()+i);i+=4;if(z>n-i)break;std::string s((char*)v.data()+i,z);auto eq=s.find('=');if(eq!=std::string::npos){auto key=s.substr(0,eq);for(auto &c:key)c=std::toupper((unsigned char)c);assign(t,key,s.substr(eq+1,2048));}i+=z;}}}}fseek(f,pos+n,SEEK_SET);if(last)break;}}}
 if(ext=="wav"){rewind(f);unsigned char b[12];uint32_t byte_rate=0,data=0;if(fread(b,1,12,f)==12&&!memcmp(b,"RIFF",4)&&!memcmp(b+8,"WAVE",4)){while(fread(b,1,8,f)==8){uint32_t n=le(b+4);long p=ftell(f);if(p<0||uint64_t(p)+n>t.audio_end)break;if(!memcmp(b,"fmt ",4)&&n>=16){unsigned char q[16];if(fread(q,1,16,f)==16)byte_rate=le(q+8);}else if(!memcmp(b,"data",4)){data=n;break;}if(fseek(f,p+n+(n&1),SEEK_SET))break;}if(byte_rate)t.duration_ms=uint64_t(data)*1000/byte_rate;}}
 if(ext=="mp3"||ext=="aac"){auto duration=frame_duration(f,t.audio_offset,t.audio_end,ext=="mp3");if(duration)t.duration_ms=duration;}
 fclose(f);return t;}
}
