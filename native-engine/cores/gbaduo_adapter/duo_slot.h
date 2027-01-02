#pragma once
#include <cstdio>
#include <vector>
#include <cstdint>
#include <cstring>
namespace duo {
constexpr size_t limit = 64u*1024u*1024u;
inline uint32_t check(const uint8_t* p,size_t n) {
    uint32_t h=2166136261u;
    for(size_t i=0;i<n;++i)h=(h^p[i])*16777619u;
    return h;
}
struct SlotFile {
    static constexpr size_t offset=16;
    std::vector<uint8_t> data;
    explicit SlotFile(size_t n):data(n+offset){}
    uint8_t* body(){return data.data()+offset;}
    size_t size()const{return data.size()-offset;}
    void seal(){
        uint32_t head[4]{0x53445042,1,uint32_t(size()),check(body(),size())};
        std::memcpy(data.data(),head,offset);
    }
    bool read(FILE* f) {
        if(!f)return false;
        bool ok=std::fread(data.data(),1,data.size(),f)==data.size() && std::fgetc(f)==EOF && !std::ferror(f);
        std::fclose(f);
        uint32_t head[4];
        std::memcpy(head,data.data(),offset);
        return ok && head[0]==0x53445042 && head[1]==1 && head[2]==size() && head[3]==check(body(),size());
    }
};
}
