#include "SDFileCatalog.hpp"
#include <dirent.h>
#include <sys/stat.h>
#include <algorithm>
#include <cctype>
namespace sd_catalog {
std::string name(const std::string &p) { auto i=p.find_last_of('/'); return p=="/sdcard"?"(katalog glowny)":i==std::string::npos?p:p.substr(i+1); }
std::string extension(const std::string &p) { auto i=p.find_last_of('.'); if(i==std::string::npos)return {}; auto s=p.substr(i+1); for(auto &c:s)c=std::tolower((unsigned char)c); return s; }
static bool natural(const std::string &a,const std::string &b) {
 size_t i=0,j=0; while(i<a.size()&&j<b.size()) { unsigned char x=a[i],y=b[j];
 if(std::isdigit(x)&&std::isdigit(y)){size_t u=i,v=j;while(u<a.size()&&a[u]=='0')++u;while(v<b.size()&&b[v]=='0')++v;size_t e=u,f=v;while(e<a.size()&&std::isdigit((unsigned char)a[e]))++e;while(f<b.size()&&std::isdigit((unsigned char)b[f]))++f;if(e-u!=f-v)return e-u<f-v;int c=a.compare(u,e-u,b,v,f-v);if(c)return c<0;i=e;j=f;continue;}
 x=std::tolower(x);y=std::tolower(y);if(x!=y)return x<y;++i;++j; } if(i==a.size()&&j==b.size())return a<b;return i==a.size(); }
static void walk(const std::string &p,std::vector<Folder>&out,unsigned depth,size_t &total){
 if(depth>8||out.size()>=512||total>=20000)return;
 DIR*d=opendir(p.c_str());if(!d)return;Folder folder{p,{}};std::vector<std::string> children;
 while(auto *e=readdir(d)){std::string n=e->d_name;if(n.empty()||n[0]=='.'||n=="System Volume Information"||n=="$RECYCLE.BIN")continue;std::string full=p+"/"+n;struct stat st{};if(stat(full.c_str(),&st))continue;if(S_ISDIR(st.st_mode)){if(children.size()<512)children.push_back(full);}else if(S_ISREG(st.st_mode)){auto ext=extension(n);if((ext=="mp3"||ext=="flac"||ext=="wav"||ext=="aac")&&folder.files.size()<4096&&total<20000){folder.files.push_back(full);++total;}}}closedir(d);
 std::sort(folder.files.begin(),folder.files.end(),natural);std::sort(children.begin(),children.end(),natural);if(!folder.files.empty())out.push_back(std::move(folder));for(auto &c:children)walk(c,out,depth+1,total);
}
std::vector<Folder> scan(const std::string &root){std::vector<Folder> o;size_t n=0;walk(root,o,0,n);return o;}
}
