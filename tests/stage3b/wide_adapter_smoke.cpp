// The pinned gba-duo tools/widetest fixture is original homebrew, not a game dump.
#include "router/runtime_router.h"
#include <cassert>
#include <cstdio>
#include <filesystem>
#include <vector>
#include <cstring>
using namespace bitprism;
struct Picture { unsigned w=0,h=0; std::vector<uint32_t> rgba; };
static void video(const LayeredVideoFrame& f, void* u){
    auto& p=*static_cast<Picture*>(u); assert(f.layerCount==1);
    auto& plane=f.layers[0].colorBuffer;
    p.w=plane.width; p.h=plane.height; assert(p.w==f.canvasWidth && p.h==f.canvasHeight);
    p.rgba.resize(size_t(p.w)*p.h);
    for(unsigned y=0;y<p.h;++y)
        std::memcpy(p.rgba.data()+size_t(y)*p.w,static_cast<const uint8_t*>(plane.data)+size_t(y)*plane.pitch,p.w*4);
}
int main(int argc,char** argv){
    assert(argc==8); // plugin, marked 16:9 test, unpatched test, GB, GBC, marked 16:10 test, empty save dir
    std::filesystem::create_directories(argv[7]);
    Picture p;
    auto run=[&](const char* path,const char* initial,auto inspect){
        RuntimeRouter r;assert(r.loadPlugin(argv[1]));auto* rt=r.getRuntime();
        RuntimeConfig cfg{};cfg.saveDir=argv[7]; cfg.dualScreenActive=true;
        HostCallbacks cb{};cb.onLayeredFrame=video;cb.userData=&p;
        assert(rt->init(cfg,cb));rt->setOption("widescreen_mode",initial);
        assert(rt->loadGame(nullptr,0,path));
        for(int i=0;i<100;++i)rt->runFrame({});
        inspect(r,rt);
        BpSecondaryFrameV1 sec{};assert(r.secondaryFrame(sec));
        if(sec.argb) assert(sec.width==480 && sec.height==320); // a genuine idle title may be captured
    };
    Picture narrow,wide;
    run(argv[2],"4_3",[&](auto&,auto*){assert(p.w==240 && p.h==160);narrow=p;});
    run(argv[2],"auto",[&](auto&,auto* rt){
        assert(p.w==284 && p.h==160);wide=p;
        rt->setOption("widescreen_mode","4_3");rt->runFrame({});assert(p.w==240);
        rt->setOption("widescreen_mode","extended");rt->runFrame({});assert(p.w==284);
    });
    unsigned differentCentre=0,realWing=0;
    for(unsigned y=0;y<160;++y){
        for(unsigned x=0;x<240;++x)
            differentCentre+=wide.rgba[y*284+x+22]!=narrow.rgba[y*240+x];
        for(unsigned x=0;x<22;++x){
            realWing+=wide.rgba[y*284+x]!=wide.rgba[y*284+22];
            realWing+=wide.rgba[y*284+262+x]!=wide.rgba[y*284+261];
        }
    }
    std::printf("centre differences %u/38400, wing pixels differing from edge %u/7040\n",differentCentre,realWing);
    assert(differentCentre==0 && realWing>1000);
    run(argv[3],"auto",[&](auto&,auto* rt){
        assert(p.w==240 && p.h==160);
        rt->setOption("widescreen_mode","extended");for(int i=0;i<10;++i)rt->runFrame({});assert(p.w==284);
        rt->setOption("widescreen_mode","auto");rt->runFrame({});assert(p.w==240);
    });
    for(int gb=4;gb<=5;++gb) {
        run(argv[gb],"auto",[&](auto&,auto* rt){
            assert(p.w==160 && p.h==144);narrow=p;
            rt->setOption("widescreen_mode","extended");for(int i=0;i<4;++i)rt->runFrame({});
            assert(p.w==256 && p.h==144);
            rt->setOption("widescreen_mode","4_3");rt->runFrame({});assert(p.w==160 && p.h==144);
        });
        run(argv[gb],"extended",[&](auto&,auto* rt){
            assert(p.w==256 && p.h==144);wide=p;
            rt->setOption("widescreen_mode","auto");rt->runFrame({});assert(p.w==160 && p.h==144);
        });
        unsigned different=0,distinct=0;
        for(unsigned y=0;y<144;++y) {
            for(unsigned x=0;x<160;++x) different+=narrow.rgba[y*160+x]!=wide.rgba[y*256+48+x];
            for(unsigned x=0;x<48;++x) {
                distinct+=wide.rgba[y*256+x]!=wide.rgba[y*256+48];
                distinct+=wide.rgba[y*256+208+x]!=wide.rgba[y*256+207];
            }
        }
        std::printf("GB%s center differences %u/23040, distinct margin pixels %u/13824\n",gb==5?"C":"",different,distinct);
        assert(different==0 && distinct>0);
    }
    run(argv[6],"auto",[&](auto&,auto*){assert(p.w==240 && p.h==160);});
    std::puts("PASS real ABI wide marker/preview/native toggle, exact composed centre, non-duplicated native PPU margins, GB/GBC actual 256x144 wide with intact original centre, unsupported 16:10 marker remains narrow");
}
