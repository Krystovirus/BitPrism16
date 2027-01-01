// SPDX-License-Identifier: GPL-3.0-only
// Original, silent test cart + mock local data; no commercial ROM/firmware used.
#include "router/runtime_router.h"
#include <algorithm>
#include <array>
#include <cstdlib>
#include <chrono>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <vector>

using namespace bitprism;
namespace fs = std::filesystem;
static const std::array<unsigned,5> offsets{0,31,32,0x2bc,2047};

static std::vector<uint8_t> cart(unsigned mapper) {
    constexpr size_t bank = 16384, banks = 8;
    std::vector<uint8_t> r(16+bank*banks+8192,0);
    r[0]='N'; r[1]='E'; r[2]='S'; r[3]=0x1a;
    r[4]=banks; r[5]=1; r[6]=(mapper & 15)<<4;
    r[7]=(mapper & 0xf0)|8; r[8]=(mapper>>8)&15;
    std::vector<uint8_t> cpu{0x78,0xd8}; // SEI, CLD
    for (size_t i=0;i<offsets.size();++i) {
        const unsigned a=0x4800+offsets[i];
        cpu.insert(cpu.end(), {0xad,(uint8_t)a,(uint8_t)(a>>8),0x8d,(uint8_t)i,0x06});
    }
    cpu.insert(cpu.end(),{0xa9,0xc3,0x8d,0x05,0x06});
    unsigned loop=0xc000+cpu.size();
    cpu.insert(cpu.end(),{0x4c,(uint8_t)loop,(uint8_t)(loop>>8)});
    for (unsigned b=0;b<banks;++b) {
        size_t base=16+b*bank;
        std::copy(cpu.begin(),cpu.end(),r.begin()+base);
        for (size_t i=0x3ffa;i<0x4000;i+=2) r[base+i+1]=0xc0;
    }
    return r;
}
static void check(bool result,const char* msg) {
    if (!result) { std::fprintf(stderr,"FAIL: %s\n",msg); std::exit(1); }
}
int main(int argc,char** argv) {
    if (argc!=2) return 2;
    fs::path directory=fs::temp_directory_path()/("bitprism-tgd-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    check(fs::create_directory(directory),"create isolated test directory");
    const auto firmware=directory/"firmware"/"tgd-window.bin";
    fs::create_directory(firmware.parent_path());
    const std::string dir=directory.string();
    RuntimeRouter router; check(router.loadPlugin(argv[1]),"load plugin");
    auto* rt=router.getRuntime(); RuntimeConfig cfg{}; cfg.saveDir=dir.c_str();
    HostCallbacks cb{}; check(rt->init(cfg,cb),"initialize");
    auto venus=cart(562), bung=cart(561);
    auto load=[&](auto& r){return rt->loadGame(r.data(),r.size(),"isolated-firmware-test.nes");};
    auto telemetry=[&](){
        InputState in{}; for(int f=0;f<3;++f) rt->runFrame(in);
        std::array<uint8_t,6> v{};
        check(rt->readMemory(MemoryDomain::WRAM,0x600,v.data(),v.size())==v.size(),"read WRAM");
        check(v[5]==0xc3,"test cartridge executed");
        return v;
    };
    check(!load(venus),"missing mapper 562 firmware rejected");
    check(load(bung),"mapper 561 works without Venus firmware");
    telemetry();
    for (auto size: {31,32,33,2047,2048,2049,0}) {
        std::vector<uint8_t> data(size);
        for (size_t i=0;i<data.size();++i) data[i]=(uint8_t)(i*37+(i/32)*11+(size==32?63:179));
        { std::ofstream out(firmware,std::ios::binary|std::ios::trunc); if(!data.empty())out.write((const char*)data.data(),data.size()); check(out.good(),"write mock data"); }
        if (size==32||size==2048) {
            check(load(venus),"accepted correctly sized firmware");
            auto result=telemetry();
            for(size_t i=0;i<offsets.size();++i) check(result[i]==data[offsets[i]&(size-1)],"CPU sees only supplied bytes");
        } else check(!load(venus),"reject wrong size; previous window never reused");
    }
    check(load(bung),"independent mapper remains usable after rejection");
    telemetry();
    router.unload(); fs::remove_all(directory);
    std::puts("PASS: missing/invalid and stale mapper 562 firmware rejected; 32/2048-byte mock windows mapped correctly; mapper 561 unaffected.");
}
