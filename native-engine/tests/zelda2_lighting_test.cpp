#include "../render/zelda2_lighting.h"
#include <cassert>
#include <cmath>
#include <iostream>
int main(){
    std::array<uint8_t,96*64> mask{};std::array<bitprism::render::Zelda2FireLight,32> lights{};
    for(int y=15;y<24;++y)for(int x=17;x<21;++x)mask[y*96+x]=7;
    for(int y=15;y<24;++y)for(int x=71;x<75;++x)mask[y*96+x]=7;
    for(int y=30;y<64;++y)for(int x=0;x<96;++x)mask[y*96+x]=2;
    mask[0]=7; // isolated pixel ignored
    auto n=bitprism::render::findZelda2FireLights(mask.data(),96,64,96,lights);
    assert(n==2);assert(std::abs(lights[0].x-18.5f)<0.001f&&std::abs(lights[1].x-72.5f)<0.001f);
    assert(std::abs(lights[0].y-19.f)<0.001f&&lights[0].count==36);
    assert(bitprism::render::findZelda2FireLights(mask.data(),96,64,1,lights)==0);
    std::cout<<"Zelda II source Fire light placement PASS\n";
}
