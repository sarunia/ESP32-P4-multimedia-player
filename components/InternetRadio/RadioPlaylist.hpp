#pragma once
#include <string>
#include <vector>
#include <algorithm>
#include <cctype>
#include <map>
#include <cstdlib>
namespace radio_playlist {
inline std::string trim(std::string s) {
    auto a=s.find_first_not_of(" \t\r\n");
    if(a==std::string::npos) return {};
    return s.substr(a,s.find_last_not_of(" \t\r\n")-a+1);
}
inline std::string lower(std::string s) {
    std::transform(s.begin(),s.end(),s.begin(),[](unsigned char c){return std::tolower(c);});
    return s;
}
inline bool http(const std::string& s) {return s.rfind("http://",0)==0||s.rfind("https://",0)==0;}
inline bool playlist_type(const std::string& s) {
    auto t=lower(s);return t.find("mpegurl")!=std::string::npos||t.find("scpls")!=std::string::npos||t.find("audio/playlist")!=std::string::npos;
}
inline bool playlist_url(const std::string& s) {
    auto t=lower(s.substr(0,s.find_first_of("?#")));
    for(auto ext:{std::string(".m3u"),std::string(".m3u8"),std::string(".pls")})
        if(t.size()>=ext.size()&&t.compare(t.size()-ext.size(),ext.size(),ext)==0)return true;
    return false;
}
inline bool looks_like(std::string s) {
    if(s.compare(0,3,"\xef\xbb\xbf")==0)s.erase(0,3);
    s=lower(trim(s));return s.rfind("#extm3u",0)==0||s.rfind("[playlist]",0)==0||http(s);
}
inline std::string resolve(const std::string& base,const std::string& ref) {
    if(http(ref))return ref;
    if(ref.empty()||ref.find(":")!=std::string::npos||!http(base))return {};
    auto scheme=base.find("://"), end=base.find_first_of("/?#",scheme+3);
    auto root=base.substr(0,end);
    if(ref.rfind("//",0)==0)return base.substr(0,scheme+1)+ref;
    if(ref[0]=='/')return root+ref;
    auto clean=base.substr(0,base.find_first_of("?#"));
    if(end==std::string::npos||end>=clean.size())return root+"/"+ref;
    if(ref[0]=='?')return clean+ref;
    return clean.substr(0,clean.rfind('/')+1)+ref;
}
struct Result {std::vector<std::string> urls;bool hls=false;};
inline Result parse(std::string s,const std::string& base) {
    Result r;
    if(s.compare(0,3,"\xef\xbb\xbf")==0)s.erase(0,3);
    std::map<unsigned,std::string> pls; std::vector<std::string> m3u;
    bool is_pls=false;
    for(size_t p=0;p<s.size();) {
        auto e=s.find('\n',p);auto line=trim(s.substr(p,e==std::string::npos?e:e-p));p=e==std::string::npos?s.size():e+1;
        auto low=lower(line);
        if(low.rfind("#ext-x-",0)==0){r.hls=true;return r;}
        if(low=="[playlist]"){is_pls=true;continue;}
        if(line.empty()||line[0]=='#'||line[0]==';')continue;
        if(is_pls){
            auto eq=line.find('=');if(eq==std::string::npos||low.rfind("file",0)!=0)continue;
            auto key=low.substr(4,eq-4);if(key.empty()||key.size()>4||key.find_first_not_of("0123456789")!=std::string::npos)continue;
            pls[static_cast<unsigned>(std::atoi(key.c_str()))]=trim(line.substr(eq+1));
        }else m3u.push_back(line);
    }
    auto add=[&](const std::string& v){auto u=resolve(base,v);if(http(u)&&u.size()<=2048&&u.find_first_of(" \t\r\n") == std::string::npos&&r.urls.size()<16&&std::find(r.urls.begin(),r.urls.end(),u)==r.urls.end())r.urls.push_back(u);};
    if(is_pls){for(const auto& item:pls)add(item.second);}else{for(const auto& item:m3u)add(item);}
    return r;
}
}
