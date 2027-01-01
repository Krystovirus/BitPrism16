// Run the real ABI router, real stock core and original test cartridges (no GUI or mock).
#include "router/runtime_router.h"
#include <cassert>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <string>
#include <vector>
using namespace bitprism;
struct Seen { unsigned w=0,h=0,frames=0; uint64_t audio=0; uint32_t first=0; };
void video(const LayeredVideoFrame& f, void* u){
    auto& t=*static_cast<Seen*>(u); assert(f.layerCount==1 && f.layers[0].kind==LayerKind::BackgroundMain);
    auto& p=f.layers[0].colorBuffer; assert(p.width==f.canvasWidth && p.height==f.canvasHeight && p.pitch==p.width*4);
    t.w=p.width;t.h=p.height;++t.frames;std::memcpy(&t.first,p.data,4);
}
void audio(const int16_t*,size_t n,uint32_t rate,void* u){assert(rate>4000); static_cast<Seen*>(u)->audio+=n;}
void log(int,const char* s,void*){std::fprintf(stderr,"%s\n",s);}
int main(int argc,char** argv){
    assert(argc==5); // absolute paths: plugin, upstream gb fixture dir, original QA GBA, empty save root
    auto games=std::filesystem::path(argv[2]); auto out=std::filesystem::path(argv[4]);
    std::filesystem::create_directories(out);
    auto run=[&](std::filesystem::path rom,const char* id,bool map,bool save,bool gba){
        RuntimeRouter router; assert(router.loadPlugin(argv[1])); auto* rt=router.getRuntime();
        auto dir=(out/id).string(); std::filesystem::create_directories(dir);
        bool priorSave=std::filesystem::exists(dir+"/battery.sav");
        Seen seen; HostCallbacks cb{}; cb.onLayeredFrame=video; cb.onAudioSamples=audio; cb.onLog=log; cb.userData=&seen;
        RuntimeConfig cfg{};cfg.saveDir=dir.c_str();cfg.dualScreenActive=true;
        assert(rt->init(cfg,cb) && rt->loadGame(nullptr,0,rom.c_str()));
        for(int i=0;i<320;++i)rt->runFrame({});
        assert(seen.frames==320 && seen.audio>0 && seen.w==(gba?240:160) && seen.h==(gba?160:144));
        BpSecondaryFrameV1 sec{}; assert(router.secondaryFrame(sec));
        if(map){
            assert(sec.width==480 && sec.height==320 && sec.argb);
            // 8x8 white/blue squares at native resolution, doubled in the view.
            uint32_t a=sec.argb[32*480+96], b=sec.argb[32*480+112], c=sec.argb[48*480+96];
            std::printf("map RGB %08x %08x %08x\n",a,b,c);
            assert((a==0xffffffffu || b==0xffffffffu) && a!=b && b==c);
            // The profile remains live simultaneously with native GB/CGB
            // wide mode, and its independent view is not resized or stretched.
            std::vector<uint32_t> mapPixels(sec.argb,sec.argb+480*320);
            rt->setOption("widescreen_mode","extended"); for(int i=0;i<8;++i)rt->runFrame({});
            assert(seen.w==256 && seen.h==144);
            assert(router.secondaryFrame(sec) && sec.width==480 && sec.height==320 && sec.argb);
            assert(!std::memcmp(sec.argb,mapPixels.data(),mapPixels.size()*sizeof(uint32_t)));
            rt->setOption("widescreen_mode","4_3");rt->runFrame({});
            assert(seen.w==160 && seen.h==144);
            assert(router.secondaryFrame(sec)&&sec.argb);
            auto first=sec.generation;rt->setOption("dual_screen_active","false");assert(router.secondaryFrame(sec) && !sec.argb && sec.generation!=first);
            for(int i=0;i<10;++i)rt->runFrame({});
            rt->setOption("dual_screen_active","true");for(int i=0;i<320;++i)rt->runFrame({});
            assert(router.secondaryFrame(sec) && sec.argb);
        } else if(sec.argb) {
            // The user's fork may capture a real title picture from the local
            // cartridge when no profile exists; it is not a map.
            assert(sec.width==480 && sec.height==320);
            auto first=sec.generation;rt->setOption("dual_screen_active","false");
            assert(router.secondaryFrame(sec) && !sec.argb && sec.generation!=first);
        }
        if(gba){
            auto idle=seen.first; InputState pressed{};pressed.buttons=BTN_A;
            for(int i=0;i<3;++i)rt->runFrame(pressed);
            std::printf("GBA idle/press RGBA words %08x %08x\n",idle,seen.first);
            assert((idle&0xff)>200 && ((seen.first>>8)&0xff)>200 && idle!=seen.first);
        }
        if(save){
            auto n=rt->getSaveDataSize(); assert(n==8192);
            std::vector<uint8_t> bytes(n);assert(rt->exportSaveData(bytes.data(),n));
            if(priorSave) assert(bytes[17]==0xa5);
            bytes[17]=0xa5;assert(rt->importSaveData(bytes.data(),n));
        }
        router.unload(); assert(!router.secondaryFrame(sec));
        if(save) assert(std::filesystem::file_size(dir+"/battery.sav")==8192 && std::filesystem::file_size(dir+"/battery.rtc")==48);
        std::printf("PASS %s: %ux%u, %u frames, %llu audio frames\n",id,seen.w,seen.h,seen.frames,(unsigned long long)seen.audio);
    };
    run(games/"gbads-test.gb","gb",false,false,false);
    run(games/"gbads-test-map.gbc","map",true,false,false);
    run(games/"gbads-test-clock.gb","clock",false,true,false);
    run(games/"gbads-test-clock.gb","clock",false,true,false);
    run(argv[3],"gba",false,false,true);
}
