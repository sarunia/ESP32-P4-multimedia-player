#pragma once
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <vector>

// Streaming Ogg FLAC mapping 1.0 (RFC 9639). No page-sized allocations.
// Chain callback is invoked before any bytes of the next native FLAC stream.
class RadioOggFlac {
    uint8_t header[27]{}, prefix[9]{}, mapping[51]{}, frame_prefix[2]{};
    size_t frame_prefix_size=0;
    bool verify_join_frame=false;
    uint8_t lace[255]{};
    size_t h=0, l=0, index=0, left=0, first_size=0;
    uint32_t serial=0, sequence=0;
    bool first=true, packet_open=false, have_page=false, eos=false;
    uint16_t metadata_remaining=0;
    bool audio_started=false, join_gap_used=false;
    bool unknown_metadata=false, skip_packet=false;
    bool capture_comment=false;
    std::vector<uint8_t> comment;
    static constexpr size_t COMMENT_LIMIT=16384;
    enum Phase { Header, Lacing, Payload } phase=Header;
    static uint32_t le(const uint8_t* p) {
        return uint32_t(p[0]) | uint32_t(p[1])<<8 | uint32_t(p[2])<<16 | uint32_t(p[3])<<24;
    }
    const char* error_="none";
    bool fail(const char* reason) { error_=reason; return false; }
public:
    const char* error() const { return error_; }
    uint32_t page_serial() const { return le(header+14); }
    uint32_t page_sequence() const { return le(header+18); }
    uint32_t previous_sequence() const { return sequence; }
    unsigned flags() const { return header[5]; }
    bool continued_packet() const { return packet_open; }
    size_t mapping_size() const { return first_size; }
    const uint8_t* mapping_prefix() const { return prefix; }
    template<class Sink, class Chain, class Comment> bool feed(const uint8_t* p,size_t n,Sink&& sink,Chain&& chain,Comment&& on_comment) {
        while(n || phase==Payload) {
            if(phase==Header) {
                if(!n) break;
                size_t k=n<27-h?n:27-h;
                memcpy(header+h,p,k);h+=k;p+=k;n-=k;
                if(h<27) continue;
                if(memcmp(header,"OggS",4)||header[4]!=0) return fail("bad capture/version");
                uint32_t s=le(header+14), q=le(header+18);
                if(eos) {
                    if(!(header[5]&2)||(header[5]&1)||q!=0||s==serial)
                        return fail("invalid BOS after EOS");
                    if(!chain(serial,sequence,s)) return fail("chain cancelled");
                    first=true; packet_open=false; have_page=false; eos=false;
                    first_size=0; metadata_remaining=0; unknown_metadata=false;
                    audio_started=false; join_gap_used=false; skip_packet=false;
                    verify_join_frame=false; frame_prefix_size=0;
                    capture_comment=false;comment.clear();
                }
                if(!have_page) {
                    if(!(header[5]&2)||(header[5]&1)) return fail("missing BOS or unexpected continuation");
                    serial=s;have_page=true;
                } else {
                    if(s!=serial) return fail("serial changed");
                    if(q!=sequence+1) {
                        // Live servers replay codec headers, then join the current audio page.
                        if(first || audio_started || join_gap_used ||
                           packet_open || (header[5]&3) || q<=sequence) {
                            return fail("page sequence gap");
                        }
                        join_gap_used=true;
                        metadata_remaining=0;
                        unknown_metadata=false;
                        verify_join_frame=true;
                    }
                    if(bool(header[5]&1)!=packet_open) return fail("continuation flag mismatch");
                    if(header[5]&2) return fail("unexpected BOS");
                }
                sequence=q;l=0;phase=Lacing;
            }
            if(phase==Lacing) {
                size_t k=n<size_t(header[26])-l?n:size_t(header[26])-l;
                if(k){memcpy(lace+l,p,k);l+=k;p+=k;n-=k;}
                if(l<header[26]) break;
                index=0;left=l?lace[0]:0;phase=Payload;
            }
            if(phase==Payload) {
                if(index==l) {
                    eos=(header[5]&4)!=0;
                    if(eos&&packet_open) return fail("EOS with incomplete packet");
                    h=0;phase=Header;continue;
                }
                if(left) {
                    if(!n) break;
                    if(!first && !packet_open && left==lace[index]) {
                        bool zero_granule=true;
                        for(unsigned g=6;g<14;++g)if(header[g])zero_granule=false;
                        skip_packet=metadata_remaining || (unknown_metadata && !audio_started && zero_granule && !verify_join_frame);
                        capture_comment=skip_packet && (p[0]&0x7f)==4;
                        comment.clear();
                    }
                    size_t k=n<left?n:left;
                    if(first) {
                        if(k>sizeof(mapping)-first_size) return fail("mapping packet too long");
                        memcpy(mapping+first_size,p,k);
                        first_size+=k;
                        memcpy(prefix,mapping,first_size<9?first_size:9);
                        if(first_size>=9 && (memcmp(prefix,"\x7f" "FLAC",5)||prefix[5]!=1||prefix[6]!=0)) return fail("not Ogg FLAC mapping 1.0");
                    } else if(!skip_packet) {
                        const uint8_t* a=p;size_t emit=k;
                        if(verify_join_frame) {
                            while(emit && frame_prefix_size<2) {
                                frame_prefix[frame_prefix_size++]=*a++;--emit;
                            }
                            if(frame_prefix_size==2) {
                                if(frame_prefix[0]!=0xff || (frame_prefix[1]&0xfe)!=0xf8) return fail("live join not FLAC frame");
                                if(!sink(frame_prefix,2)) return fail("sink cancelled");
                                verify_join_frame=false;
                            }
                        }
                        if(emit&&!sink(a,emit)) return fail("sink cancelled");
                        audio_started=true;
                    }
                    if(capture_comment){
                        if(k<=COMMENT_LIMIT-comment.size())comment.insert(comment.end(),p,p+k);
                        else {capture_comment=false;comment.clear();}
                    }
                    // Optional FLAC metadata is not emitted into the native decoder.
                    p+=k;n-=k;left-=k;
                    if(left) continue;
                }
                packet_open=lace[index]==255;
                if(!packet_open) {
                    if(first) {
                        if(first_size!=51) return fail("mapping packet length mismatch");
                        if(memcmp(mapping+9,"fLaC",4) || (mapping[13]&0x7f)!=0 ||
                           mapping[14]!=0 || mapping[15]!=0 || mapping[16]!=34) return fail("invalid STREAMINFO");
                        mapping[13]|=0x80; // STREAMINFO is the only native metadata block emitted.
                        if(!sink(mapping+9,42)) return fail("sink cancelled");
                        metadata_remaining=(uint16_t(prefix[7])<<8)|prefix[8];
                        unknown_metadata=metadata_remaining==0;
                        first=false;
                    } else if(skip_packet) {
                        if(capture_comment)on_comment(serial,comment.data(),comment.size());
                        capture_comment=false;comment.clear();
                        if(metadata_remaining)--metadata_remaining;
                    } else {
                        if(verify_join_frame) return fail("short live join frame");
                        audio_started=true;
                    }
                }
                ++index;left=index<l?lace[index]:0;
            }
        }
        return true;
    }
    template<class Sink, class Chain> bool feed(const uint8_t* p,size_t n,Sink&& sink,Chain&& chain) {
        return feed(p,n,sink,chain,[](uint32_t,const uint8_t*,size_t){});
    }
};
