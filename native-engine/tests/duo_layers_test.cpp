#include "../cores/gbaduo_adapter/duo_layers.h"
#include "../cores/gbaduo_adapter/duo_slot.h"
#include <cassert>
#include <random>
#include <iostream>
static duo::Layers out;
static uint32_t src[5*duo::stride], endColor[duo::stride];
static uint32_t bg(int rank){return 0x80000000u|(rank<<24)|0x16465b;}
int main(){
    std::mt19937 rnd(0x3c);
    for(bool gb:{false,true}) for(int water=-1;water<4;water++){
        for(unsigned i=0;i<duo::stride;i++){
            endColor[i]=duo::opaque|rnd();
            for(unsigned k=0;k<5;k++) src[k*duo::stride+i]=(rnd()%3)?(rnd()|0x80000000u):0u;
        }
        out.build(src,endColor,duo::stride,gb,water);
        for(unsigned i=0;i<duo::stride;i++){
            uint32_t actual=0;
            for(auto& row:out.pixels)if(row[i]>>24)actual=row[i];
            assert(actual==endColor[i]);
            if(water<0)assert(!out.material[i]);
        }
    }
    std::fill_n(src,5*duo::stride,0u);
    for(int k=0;k<4;k++)for(int x=0;x<4;x++)for(int y=0;y<4;y++) {
        src[duo::stride*k]=bg(x);
        src[duo::stride*4]=bg(y);
        out.build(src,endColor,1,false,k);
        assert(bool(out.pixels[2][0])==(y<=x));
        assert(bool(out.pixels[3][0])==(y>x));
        if(y<=x){assert(out.material[0]==1);assert(out.pixels[1][0]==0xff16465bu);}
        src[duo::stride*k]=0;
    }
    src[4*duo::stride]=0;
    src[0]=bg(0)|0x04000000;
    out.build(src,endColor,1,false,-1);assert(out.pixels[4][0]==endColor[0]);
    src[0]=bg(0)|0x10000000;
    out.build(src,endColor,1,true,0);assert(out.pixels[5][0]==endColor[0]&&!out.material[0]);
    duo::SlotFile state(100),copy(100);
    for(unsigned i=0;i<100;i++)state.body()[i]=rnd();
    state.seal();
    for(int test=0;test<5;test++){
        FILE* file=std::fopen("slot-test.tmp","w+b");assert(file);
        auto data=state.data;
        if(test==1)data.pop_back();
        if(test==2)data[60]^=1;
        if(test==3)data.push_back(1);
        if(test==4)data[4]=2;
        assert(std::fwrite(data.data(),1,data.size(),file)==data.size());
        std::rewind(file);
        assert(copy.read(file)==(test==0));
    }
    std::remove("slot-test.tmp");
    std::cout<<"PASS 454400 pixels, 64 BG/OBJ priority cases, FX, WIN, 5 state file cases\n";
}
