// Run against a temporary, empty save directory and a generated test cartridge.
#include "bitprism_secondary_frame.h"
#include <cassert>
#include <cstdio>
#include <cstring>
#include <string>
#include <filesystem>
using namespace bitprism;
extern "C" IRuntime* bp_create_runtime();
extern "C" void bp_destroy_runtime(IRuntime*);
static int slot=0;
static uint32_t hash=0;
static unsigned layers, width;
static void capture(const LayeredVideoFrame& f, void*) {
    layers=f.layerCount; width=f.canvasWidth;
    hash=2166136261u;
    for(unsigned i=0;i<width*f.canvasHeight;i++){
        uint32_t pixel=0;
        for(unsigned j=0;j<f.layerCount;j++){
            auto c=static_cast<const uint32_t*>(f.layers[j].colorBuffer.data)[i];
            if(c>>24)pixel=c;
        }
        assert(pixel>>24);
        hash=(hash^pixel)*16777619u;
    }
}
int main(int argc,char** argv){
    assert(argc==3);
    bool created=std::filesystem::create_directory(argv[2]);
    assert(created);
    auto* r=bp_create_runtime();
    RuntimeConfig cfg{};cfg.saveDir=argv[2];
    HostCallbacks cb{};cb.onLayeredFrame=capture;
    cb.onLog=[](int,const char* s,void*){
        if(!std::strcmp(s,"duo-slot-ok"))slot=1;
        if(!std::strcmp(s,"duo-slot-error"))slot=-1;
    };
    assert(r->init(cfg,cb) && r->loadGame(nullptr,0,argv[1]));
    for(int i=0;i<60;i++)r->runFrame({});
    assert(layers==1);
    r->setOption("load_state_slot","1");assert(slot==-1);
    for(auto id:{"1","2","3"}){
        r->setOption("widescreen_mode", *id=='2'?"extended":"4_3");
        r->setOption("duo_layers","0");
        for(int i=0;i<10;i++)r->runFrame({});
        slot=0;r->setOption("save_state_slot",id);assert(slot==1);
        r->runFrame({});auto expected=hash;
        unsigned size=width;
        for(int i=0;i<10;i++)r->runFrame({BTN_A});
        slot=0;r->setOption("load_state_slot",id);assert(slot==1);
        r->setOption("duo_layers","1");r->runFrame({});
        assert(layers==6 && size==width && expected==hash);
    }
    r->setOption("save_state_slot","4");assert(slot==-1);
    r->shutdown();bp_destroy_runtime(r);
    puts("PASS adapter: 3 slots, 2 invalid actions, Classic vs six layers");
}
