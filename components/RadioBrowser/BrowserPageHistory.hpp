#pragma once
#include "BrowserApi.hpp"
#include "BrowserPageCache.hpp"
#include <array>
namespace browser_api {
// Single search generation; metadata and compressed station records only.
class PageHistory {
    struct Entry {
        PageCache data;
        unsigned page=0,offset=0,next=0,raw=0,skipped=0;
        bool has_next=false,partial=false;
        uint64_t stamp=0;
    };
    std::array<Entry,30> slots_{};
    uint64_t clock_=0;
    size_t bytes_=0;
    void erase(Entry& e){bytes_-=e.data.bytes();e.data.clear();e.stamp=0;}
    Entry* oldest(){Entry* best=nullptr;for(auto& e:slots_)if(e.stamp&&(!best||e.stamp<best->stamp))best=&e;return best;}
public:
    static constexpr size_t limit=1024*1024;
    size_t bytes()const{return bytes_;}
    size_t count()const{size_t n=0;for(auto& e:slots_)if(e.stamp)++n;return n;}
    void clear(){for(auto& e:slots_)erase(e);clock_=0;}
    void invalidate_from(unsigned page){for(auto& e:slots_)if(e.stamp&&e.page>=page)erase(e);}
    bool save(const Query& q,const std::vector<Station>& rows,unsigned next,unsigned raw,unsigned skipped,bool has_next,bool partial){
        if(rows.empty())return false;
        PageCache snapshot;if(!snapshot.save(rows))return false;
        Entry* dst=nullptr;
        for(auto& e:slots_)if(e.stamp&&e.page==q.page){erase(e);dst=&e;break;}
        while(bytes_+snapshot.bytes()>limit){auto* e=oldest();if(!e)return false;erase(*e);}
        if(!dst)for(auto& e:slots_)if(!e.stamp){dst=&e;break;}
        if(!dst){dst=oldest();erase(*dst);}
        dst->data=std::move(snapshot);dst->page=q.page;dst->offset=raw_offset(q);dst->next=next;dst->raw=raw;dst->skipped=skipped;dst->has_next=has_next;dst->partial=partial;dst->stamp=++clock_;bytes_+=dst->data.bytes();return true;
    }
    bool load(const Query& q,Result& r){
        for(auto& e:slots_)if(e.stamp&&e.page==q.page&&e.offset==raw_offset(q)){
            Result out;if(!e.data.load(out.stations))return false;
            out.query=q;out.next_offset=e.next;out.raw_count=e.raw;out.skipped=e.skipped;out.has_next=e.has_next;
            if(e.partial)out.warning="Zapisana strona czesciowa";
            r=std::move(out);e.stamp=++clock_;return true;
        }return false;
    }
};
}
