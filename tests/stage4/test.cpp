#include "sega_runtime.cpp"
#include <iostream>
using namespace bitprism;
unsigned lastw,lasth,frames,sound,ok,nonblack,voices,checksum;
void video(const LayeredVideoFrame& f,void*) {
  ++frames;lastw=f.canvasWidth; lasth=f.canvasHeight;
  auto p=(const uint32_t*)f.layers[0].colorBuffer.data;
  for(unsigned i=0;i<lastw*lasth;i+=43){nonblack+=!!(p[i]&0xffffff);checksum=checksum*31+p[i];}
}
int main(int argc,char** argv){
 if(argc!=3)return 64;
 RuntimeConfig cfg{};cfg.saveDir=".";
 HostCallbacks cb{};cb.onLayeredFrame=video;
 cb.onAudioSamples=[](const int16_t* p,size_t n,uint32_t rate,void*){sound+=n;for(unsigned i=0;i<n*2;i+=8)voices+=!!p[i];};
 cb.onLog=[](int,const char* s,void*){if(!strcmp(s,"duo-slot-ok"))++ok;else std::cerr<<s<<' ';};
 Sega e;if(!e.init(cfg,cb)||!e.loadGame(nullptr,0,argv[1]))return 1;
 std::array<uint8_t,65536> all{};
 auto read=[&](uint32_t off,uint8_t* out,size_t len) {
     return e.readMemory(MemoryDomain::WRAM,off,out,len);
 };
 if(read(65535,all.data(),2) || read(UINT32_MAX,all.data(),1) || read(0,nullptr,1) ||
    read(0,all.data(),SIZE_MAX) || e.writeMemory(MemoryDomain::WRAM,0,all.data(),1))return 5;
 int count=atoi(argv[2]);
 for(int mode=0;mode<3;mode++){
    e.setOption("widescreen_mode",mode==1?"extended":"4_3");
    for(int i=0;i<(mode==0?count:36);i++){
       InputState in{};if(i%90==70)in.buttons=BTN_START;
       e.runFrame(in);
    }
    bool md=std::string(argv[1]).ends_with(".md");
    if(read(0,all.data(),all.size())!=(md?all.size():0))return 6;
    if(md){
       uint8_t sample[3];
       if(read(0xfffd,sample,3)!=3 || std::memcmp(sample,&all[0xfffd],3))return 7;
    }
    std::cout<<lastw<<"x"<<lasth<<" ";
    if(mode==0)e.setOption("save_state_slot","1");
 }
 e.setOption("load_state_slot","1");
 e.runFrame({});
 std::cout<<frames<<" "<<sound<<" "<<ok<<" "<<nonblack<<" "<<voices<<" "<<checksum<<std::endl;
 return ok==2&&sound&&frames?0:2;
}