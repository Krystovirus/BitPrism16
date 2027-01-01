// Build with a C++17 compiler and link the actual bsnes_hd_plugin shared library.
// Only original synthetic cartridge headers/programs and marker bytes. No BIOS or games.
#include "bitprism_runtime.h"
#include <algorithm>
#include <array>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>
extern "C" bitprism::IRuntime *bp_create_runtime();
extern "C" void bp_destroy_runtime(bitprism::IRuntime*);
namespace fs=std::filesystem;
static void check(bool v,const char* s){if(!v){std::cerr<<"FAIL "<<s<<'\n';std::exit(1);}}
static size_t video=0,audio=0,nonzero=0;
static std::string err;
static std::vector<uint8_t> cart(const char* label,uint8_t type,uint8_t sub){
  std::vector<uint8_t> out(256*1024,0);
  // 65816: wait until the open IPL announces ready, then mark WRAM as proof.
  const unsigned char code[]={0x78,0xad,0x40,0x21,0xc9,0xaa,0xd0,0xf9,0xad,0x41,0x21,0xc9,0xbb,0xd0,0xf9,0xa9,0x5a,0x8d,0x38,0x01,0x80,0xfe};
  std::copy(std::begin(code),std::end(code),out.begin());
  std::memcpy(&out[0x7fc0],label,std::min<size_t>(21,strlen(label)));
  out[0x7fbf]=sub;out[0x7fd5]=0x20;out[0x7fd6]=type;out[0x7fd7]=8;out[0x7fd8]=(sub==2?3:0);out[0x7fd9]=1;
  out[0x7fdc]=0xff;out[0x7fdd]=0xff;out[0x7ffc]=0;out[0x7ffd]=0x80;return out;
}
static void bytes(const fs::path& path,size_t n){
  // Synthetic marker data only (does not exercise the behavior of actual chip firmware).
  std::ofstream out(path,std::ios::binary);std::vector<char> v(n,0);out.write(v.data(),v.size());check(out.good(),"fixture write");
}
int main(int argc,char** argv){
  check(argc==2 || argc==3,"pass a new temporary directory and optional synthetic SPC test cartridge");const fs::path work=argv[1];
  check(!fs::exists(work),"QA path must be new");fs::create_directories(work/"firmware");
  auto root=work.string();bitprism::RuntimeConfig cfg{};cfg.saveDir=root.c_str();cfg.enableWidescreen=true;
  bitprism::HostCallbacks cb{};
  cb.onLayeredFrame=[](const bitprism::LayeredVideoFrame& f,void*){check(f.canvasWidth>256 && f.canvasHeight>=224,"wide frame");++video;};
  cb.onAudioSamples=[](const int16_t* pcm,size_t n,uint32_t rate,void*){check(rate==44100,"sample rate");audio+=n; for(size_t i=0;i<2*n;i++) nonzero+=pcm[i]!=0;};
  cb.onLog=[](int level,const char* text,void*){if(level>=2)err=text;};
  auto *rt=bp_create_runtime();check(rt && rt->init(cfg,cb),"new runtime");
  auto load=[&](std::vector<uint8_t>& v){err.clear();return rt->loadGame(v.data(),v.size(),"synthetic.sfc");};
  auto plain=cart("OPEN IPL PROBE",0,0);check(load(plain),"ordinary LoROM");
  for(int i=0;i<24;i++)rt->runFrame({});
  unsigned char sentinel=0;check(rt->readMemory(bitprism::MemoryDomain::WRAM,0x138,&sentinel,1)==1 && sentinel==0x5a,"SPC700 ready hardware ports AA/BB");
  check(video==24 && audio>1000,"actual video/audio callbacks");
  std::cout<<"SNES LoROM: 24 wide frames, "<<audio<<" stereo frames, 44100 Hz; SPC700 AA/BB marker OK\n";
  if(argc==3){
    std::ifstream file(argv[2],std::ios::binary);
    std::vector<uint8_t> v{std::istreambuf_iterator<char>(file),std::istreambuf_iterator<char>()};
    check(v.size()==32768 && load(v),"original synthetic APU upload cart");
    nonzero=0;
    for(int i=0;i<90;i++)rt->runFrame({});
    unsigned char mark=0;check(rt->readMemory(bitprism::MemoryDomain::WRAM,0x1f00,&mark,1)==1 && mark==0xa5 && nonzero>100,"121-byte APU upload, nonzero OUTX and real PCM");
    std::cout<<"Original APU test: WRAM[1f00]=a5; nonzero channel samples "<<nonzero<<'\n';
  }
  struct Case {const char* title;uint8_t type,sub;const char* file;size_t len;bool hle,sgb;};
  Case cases[]={{"TEST",3,0,"dsp1b.rom",8192,false,false},{"PILOTWINGS",3,0,"dsp1.rom",8192,false,false},{"DUNGEON MASTER",3,0,"dsp2.rom",8192,true,false},{"SD\xb6\xde\xdd\xc0\xde\xd1GX",3,0,"dsp3.rom",8192,false,false},{"TOP GEAR 3000",3,0,"dsp4.rom",8192,true,false},{"TEST",0xf3,16,"cx4.rom",3072,false,false},{"TEST",0xf3,1,"st010.rom",53248,false,false},{"2DAN MORITA SHOUGI",0xf3,1,"st011.rom",53248,false,false},{"TEST",0xf3,2,"st018.rom",163840,false,false},{"Super GAMEBOY",0xe3,0,"sgb_boot.bin",256,false,true},{"Super GAMEBOY2",0xe3,0,"sgb2_boot.bin",256,false,true}};
  for(auto c:cases){
    auto v=cart(c.title,c.type,c.sub);auto p=work/"firmware"/c.file;
    check(load(v)==c.hle,"missing file must reject unless real HLE is present");
    if(!c.hle)check(err.find(c.file)!=std::string::npos,"specific missing firmware message");
    bytes(p,c.len-1);check(load(v)==c.hle,"truncated file must not run LLE");bytes(p,c.len);
    if(c.sgb){auto comp=work/"firmware"/"sgb-cart.gb";check(!load(v) && err.find("sgb-cart.gb")!=std::string::npos,"SGB companion required");bytes(comp,32768);}
    check(load(v),"exact-size synthetic local file reaches load");
    fs::remove(p);v.resize(v.size()+c.len);check(load(v),"cartridge appendix reaches load");
    if(c.sgb)fs::remove(work/"firmware"/"sgb-cart.gb");
    std::cout<<c.file<<": missing/truncated/external/appended OK\n";
  }
  check(load(plain),"recover ordinary SNES after firmware cases");
  rt->runFrame({});bp_destroy_runtime(rt);std::cout<<"PASS\n";
}
