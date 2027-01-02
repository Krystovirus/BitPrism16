#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
#include <algorithm>
namespace bitprism::render {
// Only actual source Fire pixels (ClassicLayer.Fire -> material 7). The room's
// orange carpet, brickwork and purple drapes must not become invented lights.
struct Zelda2FireLight { float x=0, y=0, count=0; };
template<std::size_t Max>
uint32_t findZelda2FireLights(const uint8_t* tags, uint32_t width, uint32_t height,
        uint32_t pitch, std::array<Zelda2FireLight,Max>& lights) {
    if (!tags || !width || !height || pitch < width) return 0;
    uint32_t used=0;
    for(uint32_t y=0;y<height;++y) for(uint32_t x=0;x<width;++x) {
        if(tags[static_cast<std::size_t>(y)*pitch+x]!=7u) continue;
        uint32_t best=used; float dist=16.0f*16.0f;
        for(uint32_t i=0;i<used;++i) {
            float dx=float(x)-lights[i].x, dy=float(y)-lights[i].y, d=dx*dx+dy*dy;
            if(d<=dist){dist=d;best=i;}
        }
        if(best==used){if(used==Max)continue;lights[used++]={float(x),float(y),1.0f};}
        else {auto& b=lights[best]; b.count+=1.0f;b.x+=(float(x)-b.x)/b.count;b.y+=(float(y)-b.y)/b.count;}
    }
    // A lone pixel is not enough to illuminate the room. Keep deterministic
    // positions and no allocation; perfect masks remain identical in Classic.
    uint32_t n=0;for(uint32_t i=0;i<used;++i)if(lights[i].count>=3)lights[n++]=lights[i];
    return n;
}
}
