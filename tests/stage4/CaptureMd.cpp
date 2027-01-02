#include "sega_runtime.cpp"
#include <iostream>
#include <fstream>
using namespace bitprism;
unsigned lastw,lasth,frames,sound,ok,nonblack,voices,checksum;
void video(const LayeredVideoFrame& f,void*) {
  ++frames;lastw=f.canvasWidth; lasth=f.canvasHeight;
  auto p=(const uint32_t*)f.layers[0].colorBuffer.data;
  for(unsigned i=0;i<lastw*lasth;i+=43){nonblack+=!!(p[i]&0xffffff);checksum=checksum*31+p[i];}
}
int main(int argc,char** argv){
 if(argc!=4 && argc!=5)return 64;
 RuntimeConfig cfg{};cfg.saveDir=".";
 HostCallbacks cb{};cb.onLayeredFrame=video;
 cb.onAudioSamples=[](const int16_t* p,size_t n,uint32_t rate,void*){sound+=n;for(unsigned i=0;i<n*2;i+=8)voices+=!!p[i];};
 cb.onLog=[](int,const char* s,void*){if(!strcmp(s,"duo-slot-ok"))++ok;else std::cerr<<s<<' ';};
 Sega e;if(!e.init(cfg,cb)||!e.loadGame(nullptr,0,argv[1]))return 1;
 int count=atoi(argv[2]);
 bool alt=argc==5;
 std::ofstream out(argv[3],std::ios::binary);
 if(!out)return 3;

 std::array<uint8_t,65536> buf{};
 for(int i=0;i<count;++i){
   InputState in{};
   if((alt && i%181==30) || (i==130||i==270||i==430||i==610||i==850||i==1060||i==1300||i==1600||i==2000||i==2600))in.buttons=BTN_START;
   else if(alt && i%70<5)in.buttons=((i/70)%3==0)?BTN_A:((i/70)%3==1?BTN_Y:BTN_B);
   else if(!alt && i>370)in.buttons=BTN_RIGHT|((i%60<16)?BTN_A:BTN_B);
   e.runFrame(in);
   if(i%30==29) {
     if(e.readMemory(MemoryDomain::WRAM,0,buf.data(),buf.size())!=buf.size())return 4;
     out.write(reinterpret_cast<const char*>(buf.data()),buf.size());
     if(!out)return 5;
   }
 }
}
