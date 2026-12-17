#include "Cooked.h"
#include <algorithm>
#include <array>

namespace cooked {
namespace {
using Words = std::array<uint32_t,16>;
using Chain = std::array<uint32_t,8>;
constexpr Chain iv{0x6a09e667,0xbb67ae85,0x3c6ef372,0xa54ff53a,
                   0x510e527f,0x9b05688c,0x1f83d9ab,0x5be0cd19};
uint32_t Rotate(uint32_t x, unsigned n) { return (x>>n)|(x<<(32-n)); }
void Mix(uint32_t& a,uint32_t& b,uint32_t& c,uint32_t& d,uint32_t x,uint32_t y) {
    a+=b+x; d=Rotate(d^a,16); c+=d; b=Rotate(b^c,12);
    a+=b+y; d=Rotate(d^a,8); c+=d; b=Rotate(b^c,7);
}
Chain Compress(Chain cv, Words m, uint32_t index, uint32_t length, uint32_t flags) {
    Words v{};
    std::copy(cv.begin(),cv.end(),v.begin());
    std::copy_n(iv.begin(),4,v.begin()+8);
    v[12]=index; v[14]=length; v[15]=flags;
    for (int round=0; round<7; ++round) {
        for (int i=0; i<4; ++i)
            Mix(v[i],v[i+4],v[i+8],v[i+12],m[i*2],m[i*2+1]);
        for (int i=0; i<4; ++i)
            Mix(v[i],v[4+(i+1)%4],v[8+(i+2)%4],v[12+(i+3)%4],m[8+i*2],m[9+i*2]);
        constexpr int order[]={2,6,3,10,7,0,4,13,1,11,12,5,9,14,15,8};
        auto next=m;
        for (int i=0; i<16; ++i) next[i]=m[order[i]];
        m=next;
    }
    for (int i=0; i<8; ++i) cv[i]=v[i]^v[i+8];
    return cv;
}

// Unkeyed BLAKE3 for bounded in-memory IoStore payloads. Only the first
// 20 output bytes are stored. Each leaf contains up to sixteen blocks.
Chain Tree(const uint8_t* data, size_t n, uint32_t index, bool root) {
    constexpr unsigned Start=1, End=2, Parent=4, Root=8;
    const auto flag=root ? Root : 0;
    if (n>1024) {
        size_t split=1024;
        while (split*2<n) split*=2;
        auto left=Tree(data,split,index,false);
        auto right=Tree(data+split,n-split,index+uint32_t(split/1024),false);
        Words parent{};
        std::copy(left.begin(),left.end(),parent.begin());
        std::copy(right.begin(),right.end(),parent.begin()+8);
        return Compress(iv,parent,0,64,Parent|flag);
    }
    auto cv=iv;
    for (size_t offset=0;;offset+=64) {
        auto length=uint32_t(std::min<size_t>(64,n-offset));
        Words block{};
        for (size_t i=0; i<length; ++i)
            block[i/4]|=uint32_t(data[offset+i])<<(8*(i%4));
        bool last=offset+length==n;
        cv=Compress(cv,block,index,length,(offset ? 0 : Start)|(last ? End|flag : 0));
        if (last) return cv;
    }
}
}

Bytes ChunkHash(const Bytes& bytes) {
    auto result=Tree(bytes.data(),bytes.size(),0,true);
    Bytes out(20);
    for (size_t i=0; i<5; ++i) Set(out,i*4,result[i]);
    return out;
}
}
