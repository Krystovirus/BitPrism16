// Exercise immutable publication with a real GBC profile and simulated slow
// rendering AFTER publication; no mocked emulation output.
#include "router/secondary_mailbox.h"
#include "router/runtime_router.h"
#include <atomic>
#include <cassert>
#include <chrono>
#include <filesystem>
#include <thread>
#include <cstdio>
using namespace bitprism;
using namespace std::chrono_literals;
int main(int argc,char** argv){
    assert(argc==4);
    std::filesystem::create_directories(argv[3]);
    RuntimeRouter rt; assert(rt.loadPlugin(argv[1]));
    RuntimeConfig cfg{}; cfg.saveDir=argv[3]; cfg.dualScreenActive=false;
    HostCallbacks cb{};
    assert(rt.getRuntime()->init(cfg,cb) && rt.getRuntime()->loadGame(nullptr,0,argv[2]));
    SecondaryMailbox box;
    box.invalidate(false);
    for(int i=0;i<30;++i)rt.getRuntime()->runFrame({});
    BpSecondaryFrameV1 idle{}; assert(rt.secondaryFrame(idle) && !idle.argb);
    // Android starts with its Presentation not yet created. Enabling the
    // display must initialize the real profile without restarting the game.
    box.setEnabled(true);
    rt.getRuntime()->setOption("dual_screen_active","1");
    for(int i=0;i<320;++i)rt.getRuntime()->runFrame({});
    BpSecondaryFrameV1 frame{}; assert(rt.secondaryFrame(frame) && frame.argb);
    auto route=box.route();
    box.publish(route,frame);
    SecondaryMailbox::Snapshot first{};assert(box.trySnapshot(-1,first) && first.image);
    assert(first.image->argb[32*480+96]==0xffffffffu);
    std::atomic<bool> rendering{false};
    std::thread emu([&]{
        // Runtime runs before GPU: UI must remain independent while GPU is busy.
        rendering=true;
        std::this_thread::sleep_for(350ms);
        // Old in-flight producer must never resurrect a cleared frame.
        box.publish(route,frame);
        rendering=false;
    });
    while(!rendering)std::this_thread::yield();
    auto start=std::chrono::steady_clock::now();
    for(int i=0;i<1000;++i){
        SecondaryMailbox::Snapshot s{};
        assert(!box.trySnapshot(first.token,s));
    }
    assert(std::chrono::steady_clock::now()-start<200ms);
    box.setEnabled(false);
    SecondaryMailbox::Snapshot clear{};assert(box.trySnapshot(first.token,clear) && !clear.image);
    box.setEnabled(true);
    SecondaryMailbox::Snapshot attach{};assert(box.trySnapshot(clear.token,attach) && !attach.image);
    emu.join(); // stale publication after reattach rejected by epoch
    SecondaryMailbox::Snapshot missed{};assert(!box.trySnapshot(attach.token,missed));
    rt.getRuntime()->setOption("dual_screen_active","0");
    for(int i=0;i<8;i++)rt.getRuntime()->runFrame({});
    rt.getRuntime()->setOption("dual_screen_active","1");
    for(int i=0;i<320;i++)rt.getRuntime()->runFrame({});
    assert(rt.secondaryFrame(frame) && frame.argb);
    box.publish(box.route(),frame);
    SecondaryMailbox::Snapshot again{};assert(box.trySnapshot(attach.token,again) && again.image);
    assert(again.image->argb[32*480+112]==0xff0000ffu);
    box.invalidate(false);rt.unload();
    SecondaryMailbox::Snapshot stopped{};assert(box.trySnapshot(again.token,stopped) && !stopped.image);
    // Owned snapshot can survive plugin teardown without dangling pointer.
    assert(first.image->argb[32*480+96]==0xffffffffu);
    assert(again.image->argb[32*480+112]==0xff0000ffu);
    std::puts("PASS real GBC map + 1000 nonblocking polls during slow render, detach/reattach epoch, stale rejection and retained-frame lifetime after dlclose");
}
