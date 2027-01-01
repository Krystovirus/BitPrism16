// SPDX-License-Identifier: GPL-3.0-only
#include "router/runtime_option_queue.h"
#include <cassert>
#include <chrono>
#include <future>
#include <iostream>
#include <map>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

using bitprism::RuntimeOptionQueue;
using namespace std::chrono_literals;

int main() {
    RuntimeOptionQueue queue;
    assert(queue.epoch() == 0);
    assert(!queue.enqueue(0,"preset","ultra"));
    const auto old=queue.open();
    assert(old && queue.epoch()==old);
    std::mutex runtimeLock;
    std::promise<void> gpuEntered, releaseGpu;
    auto gpuReady=gpuEntered.get_future();
    auto release=releaseGpu.get_future();
    std::thread render([&]{
        std::lock_guard lock(runtimeLock);
        gpuEntered.set_value();
        release.wait(); // stand-in for a slow synchronous GPU render callback
    });
    gpuReady.wait();
    auto ui=std::async(std::launch::async,[&]{
        for(int i=0;i<1000;i++) {
            assert(queue.enqueue(old,"preset","pure"));
            assert(queue.enqueue(old,"graphics_style","classic"));
            assert(queue.enqueue(old,"pbr_normals","0"));
        }
        // Equivalent to the UI Classic -> UHD 3D selection.
        assert(queue.enqueue(old,"preset","ultra"));
        assert(queue.enqueue(old,"pbr_normals","1"));
        assert(queue.enqueue(old,"radiance_gi","1"));
        assert(queue.enqueue(old,"water_ssr","1"));
        assert(queue.enqueue(old,"graphics_style","uhd_3d"));
        assert(queue.enqueue(old,"widescreen_mode","extended"));
        assert(queue.enqueue(old,"dual_screen_active","1"));
        assert(queue.enqueue(old,"nes_region","pal"));
        assert(queue.enqueue(old,"audio_muted","1"));
        assert(!queue.enqueue(old,"save_state_slot","1"));
        assert(!queue.enqueue(old,"load_state_slot","1"));
        assert(!queue.enqueue(old,"fds_flip_disk","1"));
        assert(!queue.enqueue(old,"unknown_plugin_option","value"));
    });
    // The preference producer must finish before the slow GPU is allowed to
    // release the engine lock, with no runtime callback on the UI thread.
    const auto nonblocking=ui.wait_for(350ms)==std::future_status::ready;
    releaseGpu.set_value();
    render.join();
    ui.get();
    assert(nonblocking);
    std::vector<std::string> log;
    std::map<std::string,std::string> current;
    auto consume=[&](auto epoch) {
        for(auto& o:queue.take(epoch)) {
            current[o.key]=o.value;
            log.push_back(o.key+"="+o.value);
        }
    };
    {
        std::lock_guard lock(runtimeLock);
        consume(old); // game thread's pre-frame drain
    }
    const std::vector<std::string> expect{
        "preset=ultra","pbr_normals=1","radiance_gi=1","water_ssr=1","graphics_style=uhd_3d",
        "widescreen_mode=extended","dual_screen_active=1","nes_region=pal","audio_muted=1"
    };
    assert(log==expect);
    assert(current["graphics_style"]=="uhd_3d" && current["preset"]=="ultra");
    assert(queue.take(old).empty());
    // While no frames run (e.g. UI menu), the latest settings stay pending.
    // Relative order of latest distinct writes survives coalescing.
    assert(queue.enqueue(old,"widescreen_mode","4_3"));
    assert(queue.enqueue(old,"widescreen","1"));
    assert(queue.enqueue(old,"widescreen_mode","extended"));
    auto pending=queue.take(old);
    assert(pending.size()==2 && pending[0].key=="widescreen" && pending[1].key=="widescreen_mode");
    assert(pending[1].value=="extended");

    // A synchronous save/reset path drains earlier preferences under the same
    // runtime lock before the action; action options themselves are never queued.
    log.clear();
    assert(queue.enqueue(old,"nes_region","ntsc"));
    {
        std::lock_guard lock(runtimeLock);
        consume(old);
        log.push_back("save_state_slot=1");
    }
    assert((log==std::vector<std::string>{"nes_region=ntsc","save_state_slot=1"}));
    assert(current["nes_region"]=="ntsc");

    // Pending old preferences cannot affect the replacement cartridge.
    assert(queue.enqueue(old,"preset","pure"));
    queue.close();
    assert(queue.epoch()==0 && queue.take(old).empty());
    assert(!queue.enqueue(old,"preset","balanced"));
    const auto fresh=queue.open();
    assert(fresh!=old);
    assert(!queue.enqueue(old,"graphics_style","classic"));
    assert(queue.take(old).empty());
    assert(queue.enqueue(fresh,"preset","balanced"));
    assert(queue.take(old).empty());
    auto next=queue.take(fresh);
    assert(next.size()==1 && next[0].key=="preset" && next[0].value=="balanced");
    assert(queue.take(fresh).empty());
    std::cout << "PASS runtime preference queue: 350ms render contention, latest-setting order, synchronous prefix, stale epochs\n";
}
