#pragma once
#include "BrowserTypes.hpp"
namespace rb_search {
struct Preset { const char* label; const char* tag; const char* country; const char* codec; unsigned min; unsigned sort; };
inline constexpr Preset presets[]={
    {"TOP","","","",0,0},{"POLSKA","","PL","",0,0},{"HI-FI","","","",320,1},
    {"FLAC","","","FLAC",0,1},{"TRENDY","","","",0,4},
    {"80s","80s","","",0,0},{"90s","90s","","",0,0},{"ITALO DISCO","italo disco","","",0,0},
    {"EURODANCE","eurodance","","",0,0},{"ROCK","rock","","",0,0},{"JAZZ","jazz","","",0,0}
};
inline browser_api::Query preset(unsigned n){
    browser_api::Query q;
    if(n>=sizeof(presets)/sizeof(presets[0]))return q;
    const auto& p=presets[n];q.tag=p.tag;q.country=p.country;q.codec=p.codec;q.min_bitrate=p.min;q.sort=p.sort;return q;
}
inline bool same_filter(const browser_api::Query& a,const browser_api::Query& b){
    return a.name==b.name&&a.tag==b.tag&&a.country==b.country&&a.codec==b.codec&&a.language==b.language&&a.min_bitrate==b.min_bitrate&&a.max_bitrate==b.max_bitrate&&a.sort==b.sort&&a.hide_broken==b.hide_broken;
}
inline std::string short_field(const std::string& s){
    if(s.size()<=32)return s.empty()?"dowolny":s;
    size_t n=29;while(n&& (static_cast<unsigned char>(s[n])&0xc0)==0x80)--n;
    return s.substr(0,n)+"...";
}
inline std::string summary(const browser_api::Query& q){
    if(!browser_api::valid(q))return "Niepoprawne kryteria: sprawdz kraj ISO, dlugosc pol i zakres bitrate.";
    const char* label="WLASNY";
    for(unsigned i=0;i<sizeof(presets)/sizeof(presets[0]);++i)if(same_filter(q,preset(i))){label=presets[i].label;break;}
    static constexpr const char* sorts[]={"popularne","bitrate malejaco","nazwa A-Z","glosy","trendy"};
    return std::string("FILTR: ")+label+" | Nazwa: "+short_field(q.name)+" | Gatunek: "+short_field(q.tag)+
        "\nKraj: "+short_field(q.country)+" | Jezyk: "+short_field(q.language)+" | Kodek: "+short_field(q.codec)+
        "\nBitrate: "+(q.min_bitrate?std::to_string(q.min_bitrate):"dowolny")+" - "+(q.max_bitrate?std::to_string(q.max_bitrate):"dowolny")+" kb/s | Sort: "+sorts[q.sort]+" | "+(q.hide_broken?"sprawdzone":"wszystkie")+
        "\nSZUKAJ zatwierdza kryteria. POWROT nie uruchamia API.";
}
}
