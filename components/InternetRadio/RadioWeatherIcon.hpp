#pragma once
#include <cstdint>
#include <cstdlib>
#include <string>
namespace radio_weather_icon {
constexpr int W=48,H=48;
constexpr uint16_t rgb(unsigned r,unsigned g,unsigned b){return uint16_t(((r&248)<<8)|((g&252)<<3)|(b>>3));}
inline void pixel(uint16_t*p,int x,int y,uint16_t c){if(x>=0&&x<W&&y>=0&&y<H)p[y*W+x]=c;}
inline void disc(uint16_t*p,int cx,int cy,int r,uint16_t c){for(int y=-r;y<=r;++y)for(int x=-r;x<=r;++x)if(x*x+y*y<=r*r)pixel(p,cx+x,cy+y,c);}
inline void line(uint16_t*p,int x0,int y0,int x1,int y1,uint16_t c){int dx=std::abs(x1-x0),sx=x0<x1?1:-1;int dy=-std::abs(y1-y0),sy=y0<y1?1:-1;int err=dx+dy;for(;;){pixel(p,x0,y0,c);if(x0==x1&&y0==y1)break;int e=2*err;if(e>=dy){err+=dy;x0+=sx;}if(e<=dx){err+=dx;y0+=sy;}}}
inline void cloud(uint16_t*p,uint16_t c){disc(p,13,24,8,c);disc(p,24,18,11,c);disc(p,35,25,9,c);for(int y=23;y<34;++y)for(int x=13;x<36;++x)pixel(p,x,y,c);}
inline void draw(uint16_t*p,const std::string&code){
    const auto bg=rgb(16,36,59),yellow=rgb(255,215,0),white=rgb(225,237,247),grey=rgb(176,196,222),blue=rgb(102,204,255);
    for(int i=0;i<W*H;++i)p[i]=bg;
    if(code.size()<2)return;
    auto kind=code.substr(0,2);
    bool night=code.size()>2&&code[2]=='n';
    if(kind=="01"||kind=="02"){
        int x=kind=="02"?32:24,y=kind=="02"?13:24;
        disc(p,x,y,10,night?grey:yellow);
        if(night)disc(p,x+5,y-4,9,bg);
        else{
            line(p,x,y-15,x,y-12,yellow);line(p,x,y+12,x,y+15,yellow);
            line(p,x-15,y,x-12,y,yellow);line(p,x+12,y,x+15,y,yellow);
            line(p,x-11,y-11,x-9,y-9,yellow);line(p,x+9,y+9,x+11,y+11,yellow);
            line(p,x-11,y+11,x-9,y+9,yellow);line(p,x+9,y-9,x+11,y-11,yellow);
        }
        if(kind=="01")return;
    }
    cloud(p,kind=="04"?grey:white);
    if(kind=="09"||kind=="10"||kind=="11"){
        for(int x:{14,25,36})line(p,x,36,x-3,42,blue);
        if(kind=="11"){line(p,24,31,20,39,yellow);line(p,20,39,26,38,yellow);line(p,26,38,21,46,yellow);}
    }else if(kind=="13"){
        for(int x:{14,25,36}){line(p,x-2,39,x+2,39,white);line(p,x,37,x,41,white);}
    }else if(kind=="50"){
        for(int y:{36,40,44})line(p,7,y,42,y,grey);
    }
}
}
