#pragma once
#include <algorithm>
#include <cctype>
#include <cstdint>
#include <string>
#include <vector>
namespace browser_api {
constexpr unsigned page_size=99;
constexpr unsigned automatic_offset=UINT32_MAX;
constexpr unsigned max_raw_offset=300000;
struct Station {
    std::string name,url,uuid,country,codec;
    unsigned bitrate=0;
    std::string alternate_url{}; // RAM only, existing RBF1 NVS format unchanged
};
struct Query {
    std::string name,tag,country,codec,language;
    unsigned min_bitrate=0,max_bitrate=0,page=0;
    unsigned offset=automatic_offset;
    // 0=popular, 1=bitrate, 2=name, 3=votes, 4=trending
    unsigned sort=0;
    bool hide_broken=true;
};
inline bool uuid_valid(const std::string& s) {
    if(s.size()!=36)return false;
    for(size_t i=0;i<s.size();++i){
        if(i==8||i==13||i==18||i==23){if(s[i]!='-')return false;}
        else if(!std::isxdigit(static_cast<unsigned char>(s[i])))return false;
    }
    return true;
}
inline std::string upper(std::string s){for(char& c:s)c=static_cast<char>(std::toupper(static_cast<unsigned char>(c)));return s;}
inline std::string lower(std::string s){for(char& c:s)c=static_cast<char>(std::tolower(static_cast<unsigned char>(c)));return s;}
inline bool country_valid(const std::string& s){return s.empty()||(s.size()==2&&s[0]>='A'&&s[0]<='Z'&&s[1]>='A'&&s[1]<='Z');}
inline bool url_valid(const std::string& s){
    const size_t start=s.compare(0,8,"https://")==0?8:s.compare(0,7,"http://")==0?7:0;
    if(!start||s.size()<=start||s.size()>4096)return false;
    for(unsigned char c:s)if(c<=32||c==127||c=='\\')return false;
    const auto end=s.find_first_of("/?#",start);
    const auto authority=s.substr(start,end==std::string::npos?std::string::npos:end-start);
    return !authority.empty()&&authority.find('@')==std::string::npos;
}
inline bool text_valid(const std::string& s,size_t max,bool empty=true){
    if(s.size()>max||(!empty&&s.empty()))return false;
    for(unsigned char c:s)if(c<32||c==127)return false;
    return true;
}
inline bool same(const Station& a,const Station& b){return (!a.uuid.empty()&&!b.uuid.empty()&&a.uuid==b.uuid)||(!a.url.empty()&&a.url==b.url);}
inline bool supported_codec(const std::string& codec){
    const auto c=upper(codec);
    return c=="MP3"||c=="AAC"||c=="AAC+"||c=="HE-AAC"||c=="HE-AACV2"||c=="FLAC"||c=="OGG"||c=="VORBIS"||c=="OPUS"||c=="OGG FLAC"||c=="OGG VORBIS"||c=="OGG OPUS";
}
inline bool hls_url(const std::string& url){auto s=lower(url);const auto n=s.find_first_of("?#");if(n!=std::string::npos)s.resize(n);return s.size()>=5&&s.compare(s.size()-5,5,".m3u8")==0;}
inline std::string trim(std::string s){size_t a=s.find_first_not_of(" \t\r\n");if(a==std::string::npos)return {};s.erase(0,a);s.erase(s.find_last_not_of(" \t\r\n")+1);return s;}
inline std::string encode(const std::string& s){
    static constexpr char hex[]="0123456789ABCDEF";
    std::string out;out.reserve(s.size()*3);
    for(unsigned char c:s){if((c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9')||c=='-'||c=='_'||c=='.'||c=='~')out+=static_cast<char>(c);else{out+='%';out+=hex[c>>4];out+=hex[c&15];}}
    return out;
}
inline bool valid(const Query& q){return text_valid(q.name,128)&&text_valid(q.tag,96)&&country_valid(q.country)&&text_valid(q.codec,20)&&text_valid(q.language,40)&&q.min_bitrate<=10000&&q.max_bitrate<=10000&&(!q.max_bitrate||q.min_bitrate<=q.max_bitrate)&&q.page<=999&&(q.offset==automatic_offset||q.offset<=max_raw_offset)&&q.sort<5;}
inline unsigned raw_offset(const Query& q){return q.offset==automatic_offset?q.page*page_size:q.offset;}
inline std::string search_path(const Query& q,unsigned limit=page_size){
    static const char* order[]={"clickcount","bitrate","name","votes","clicktrend"};
    if(!valid(q)||!limit||limit>page_size)return {};
    std::string s="/json/stations/search?limit="+std::to_string(limit)+"&offset="+std::to_string(raw_offset(q))+"&order="+order[q.sort]+"&reverse="+(q.sort==2?"false":"true")+"&hidebroken="+(q.hide_broken?"true":"false");
    auto add=[&](const char* k,const std::string& v){if(!v.empty()){s+='&';s+=k;s+='=';s+=encode(v);}};
    add("name",q.name);add("tag",q.tag);add("countrycode",q.country);add("codec",q.codec);add("language",q.language);
    if(q.min_bitrate)add("bitrateMin",std::to_string(q.min_bitrate));
    if(q.max_bitrate)add("bitrateMax",std::to_string(q.max_bitrate));
    return s;
}
// Finds one complete object in a top-level JSON array; no full-tree allocation.
// Calls the visitor on [begin,end), including the closing brace.
// Actual JSON syntax inside each object is verified separately by cJSON.
template<class Visitor> bool visit_array(const char* data,size_t n,Visitor visit){
    size_t i=0;auto ws=[&](){while(i<n&&(data[i]==' '||data[i]=='\r'||data[i]=='\n'||data[i]=='\t'))++i;};
    ws();if(i==n||data[i++]!='[')return false;ws();
    if(i<n&&data[i]==']'){++i;ws();return i==n;}
    for(;;){
        ws();if(i==n||data[i]!='{')return false;size_t begin=i;unsigned depth=0;char closing[32]{};bool str=false,esc=false,closed=false;
        for(;i<n;++i){
            const char c=data[i];if(i-begin>=32768)return false;
            if(str){if(esc)esc=false;else if(c=='\\')esc=true;else if(c=='"')str=false;continue;}
            if(c=='"'){str=true;continue;}
            if(c=='{'||c=='['){if(depth>=32)return false;closing[depth++]=c=='{'?'}':']';}
            else if(c=='}'||c==']'){if(!depth||closing[depth-1]!=c)return false;if(--depth==0){++i;closed=true;break;}}
        }
        if(!closed||!visit(begin,i))return false;
        ws();if(i==n)return false;const char c=data[i++];if(c==']'){ws();return i==n;}if(c!=',')return false;
    }
}
}
