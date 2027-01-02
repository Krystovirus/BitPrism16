#pragma once
#include <cstdint>
#include <array>
#include <algorithm>
namespace duo {
constexpr unsigned stride = 284u * 160u;
constexpr uint32_t opaque = 0xff000000u;
inline uint32_t rgba(uint32_t p) {
    return opaque | (p & 0xffffffu); // mGBA native colour, before libretro XRGB conversion
}
// The source stores independent BG0..3, OBJ samples, including occluded
// pixels. Equal priorities resolve to OBJ, then the lower BG index.
// 'final' is the authoritative output after windowing and colour math.
struct Layers {
    std::array<std::array<uint32_t,stride>,6> pixels{};
    std::array<uint8_t,stride> material{};
    void build(const uint32_t* src,const uint32_t* final,unsigned count,bool gb,int water) {
        for(auto& row:pixels) std::fill_n(row.begin(),count,0);
        std::fill_n(material.begin(),count,0);
        for(unsigned i=0;i<count;++i) {
            uint32_t obj=src[4*stride+i];
            int top=-1, rank=99, far=-1, farRank=-1;
            for(int k=0;k<(gb?1:4);++k) {
                uint32_t p=src[k*stride+i];
                if(!(p>>31)) continue;
                int key=((p>>24)&3)*5+k+1;
                if(key<rank){top=k;rank=key;}
                if(key>farRank){farRank=key;far=k;}
            }
            const uint32_t bg=top<0?0:src[top*stride+i];
            const bool sprite=(obj>>31) && (gb || int((obj>>24)&3)*5<rank);
            const bool window=gb && (bg&0x10000000u);
            const bool cover=!gb && (obj>>31) && !sprite;
            const uint32_t color=final[i];
            if(far>=0) pixels[0][i]=rgba(src[far*stride+i]);
            // Keep the real floor beneath a sprite. At backdrop-only sites
            // use the composed sample, never a guess at an unseen tile.
            pixels[1][i]=sprite && top>=0 ? rgba(bg) : color;
            if(top>=0 && top==water && !window && !cover) material[i]=1;
            if(!gb && ((sprite?obj:bg)&0x04000000u)) {
                // BLDCNT target. mGBA already applied the exact coefficients.
                pixels[4][i]=color;
            } else if(sprite) pixels[2][i]=color;
            else if(window) pixels[5][i]=color;
            else if(cover) pixels[3][i]=color;
            else if(!gb && top>=0 && rank>=11 && top!=water) {
                pixels[0][i]=color; pixels[1][i]=0;
            }
        }
    }
};
}
