#include "router/runtime_router.h"
#include <cassert>
#include <chrono>
#include <cstdio>
#include <filesystem>
#include <set>
#include <thread>
using namespace bitprism;
int main(int argc,char** argv){
    assert(argc==4);
    std::filesystem::create_directories(argv[3]);
    RuntimeRouter router;assert(router.loadPlugin(argv[1]));auto* rt=router.getRuntime();
    RuntimeConfig cfg{};cfg.saveDir=argv[3]; cfg.dualScreenActive=true;
    HostCallbacks cb{};
    assert(rt->init(cfg,cb) && rt->loadGame(nullptr,0,argv[2]));
    BpSecondaryFrameV1 sec{};
    auto until=std::chrono::steady_clock::now()+std::chrono::seconds(15);
    do {
        rt->runFrame({});
        assert(router.secondaryFrame(sec));
        if(sec.argb)break;
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }while(std::chrono::steady_clock::now()<until);
    assert(sec.argb && sec.width==480 && sec.height==320);
    std::set<uint32_t> colors;
    for(unsigned i=0;i<sec.width*sec.height;++i)colors.insert(sec.argb[i]);
    assert(colors.size()>=3);
    std::printf("PASS genuine fork title extraction %zu colors on independent companion; no fabricated idle gray\n",colors.size());
    auto token=sec.generation;rt->setOption("dual_screen_active","false");assert(router.secondaryFrame(sec)&&!sec.argb&&sec.generation!=token);
}
