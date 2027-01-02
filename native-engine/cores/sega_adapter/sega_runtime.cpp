// BitPrism Sega cartridge frontend. The unmodified GX Wide core is a separate DSO.
#include "bitprism_secondary_frame.h"
#include <libretro.h>
#include "duo_slot.h"
#include <algorithm>
#include <array>
#include <bit>
#include <cctype>
#include <cstdio>
#include <cstring>
#include <dlfcn.h>
#include <string>
#include <vector>
#include <unistd.h>

namespace {
using namespace bitprism;

#define CORE_API(F) F(retro_set_controller_port_device) F(retro_api_version) F(retro_init) F(retro_deinit) \
 F(retro_set_environment) F(retro_set_video_refresh) F(retro_set_audio_sample) \
 F(retro_set_audio_sample_batch) F(retro_set_input_state) F(retro_set_input_poll) \
 F(retro_load_game) F(retro_unload_game) F(retro_run) F(retro_reset) F(retro_serialize_size) F(retro_serialize) F(retro_unserialize) \
 F(retro_get_memory_data) F(retro_get_memory_size) F(retro_get_system_av_info)
struct Core {
    void* so = nullptr;
#define DECLARE(f) decltype(&::f) f = nullptr;
    CORE_API(DECLARE)
#undef DECLARE
    bool open() {
        so = dlopen("libgxwide_core.so", RTLD_NOW | RTLD_LOCAL);
        if (!so) return false;
#define RESOLVE(f) if (!(f = reinterpret_cast<decltype(f)>(dlsym(so, #f)))) return false;
        CORE_API(RESOLVE)
#undef RESOLVE
        return retro_api_version() == RETRO_API_VERSION;
    }
    void close() { if (so) dlclose(so); *this = {}; }
};

bool writeAtomic(const std::string& path, const uint8_t* src, size_t n) {
    std::string tmp = path + ".tmp";
    FILE* f = std::fopen(tmp.c_str(), "wb");
    if (!f) return false;
    bool ok = std::fwrite(src, 1, n, f) == n && std::fflush(f) == 0 && fsync(fileno(f)) == 0;
    ok = std::fclose(f) == 0 && ok;
    if (ok && std::rename(tmp.c_str(), path.c_str()) == 0) return true;
    std::remove(tmp.c_str()); return false;
}

class Sega final : public IRuntime {
public:
    RuntimeInfo getInfo() const override {
        return {"sega", "Genesis Plus GX Wide", "b7ad005", RuntimeType::Emulator, CAP_MEMORY_ACCESS};
    }
    bool init(const RuntimeConfig& config, const HostCallbacks& host) override {
        if (self) return false;
        cb = host;
        dir = config.saveDir ? config.saveDir : "";
        if (dir.empty() || !core.open()) {
            const char* error = dlerror();
            if (cb.onLog) cb.onLog(2, error ? error : "GX Wide: missing core or save directory", cb.userData);
            core.close(); return false;
        }
        self = this;
        core.retro_set_environment(environment);
        core.retro_set_video_refresh(video);
        core.retro_set_input_poll([]{});
        core.retro_set_input_state(input);
        core.retro_set_audio_sample([](int16_t l,int16_t r) { int16_t v[]{l,r}; audio(v,1); });
        core.retro_set_audio_sample_batch(audio);
        core.retro_init(); return true;
    }
    bool loadGame(const uint8_t*, size_t, const char* path) override {
        if (!path || self!=this || loaded) return false;
        filename=path;
        const auto dot=filename.rfind('.');
        if(dot==std::string::npos) return false;
        const auto ext=filename.substr(dot);
        md=ext==".md"; gg=ext==".gg";
        if(!md && !gg && ext!=".sms") return false;
        core.retro_set_controller_port_device(0,md ? RETRO_DEVICE_SUBCLASS(RETRO_DEVICE_JOYPAD,1) : RETRO_DEVICE_JOYPAD);
        retro_game_info game{}; game.path = filename.c_str();
        if (!(loaded = core.retro_load_game(&game))) return false;
        retro_system_av_info av{}; core.retro_get_system_av_info(&av);
        setTiming(av);
        for (auto& slot : slots) restore(slot);
        return true;
    }
    void runFrame(const InputState& in) override {
        if (!loaded) return;
        buttons = in.buttons;
        core.retro_run();
        if (++frameCounter % 300 == 0) flush();
    }
    void reset() override { if (loaded) { core.retro_reset();  } }
    void shutdown() override {
        if (self != this) return;
        if (loaded) { if(frameCounter) flush(); core.retro_unload_game(); loaded = false; }
        core.retro_deinit(); core.close(); self = nullptr;

    }
    ~Sega() override { shutdown(); }
    bool stateAction(bool save,int slot) {
        if (!loaded || slot<1 || slot>3 || !frameCounter) return false;
        const auto n=core.retro_serialize_size();
        if(!n || n>duo::limit)return false;
        duo::SlotFile file(n);
        auto path=dir+"/gx-slot-"+std::to_string(slot)+".bps";
        if(save) {
            if(!core.retro_serialize(file.body(),n)) return false;
            file.seal();
            return writeAtomic(path,file.data.data(),file.data.size());
        }
        if(!file.read(std::fopen(path.c_str(),"rb")))return false;
        if(!core.retro_unserialize(file.body(),n))return false;

        return true;
    }
    void setOption(const char* key,const char* val) override {
        if (!key || !val) return;
        if(!std::strcmp(key,"save_state_slot")||!std::strcmp(key,"load_state_slot")){
            bool success=stateAction(*key=='s',val[0] && !val[1]?val[0]-'0':-1);
            if(cb.onLog)cb.onLog(success?0:2,success?"duo-slot-ok":"duo-slot-error",cb.userData);
            return;
        }
        if (!std::strcmp(key,"widescreen_mode")) {
            bool next=std::strcmp(val,"extended")==0;
            if(next!=wide) { wide=next; updated=true; }
        }
    }
    // Called under the engine's runtimeMutex. Return 68000 bus order, never a
    // pointer into a live core. GX stores 16-bit words in native byte order.
    size_t readMemory(MemoryDomain domain, uint32_t offset,
                      uint8_t* out, size_t count) const override {
        constexpr size_t length = 0x10000;
        if (!loaded || !md || domain != MemoryDomain::WRAM || !out || !count ||
            offset >= length || count > length - offset ||
            core.retro_get_memory_size(RETRO_MEMORY_SYSTEM_RAM) != length) return 0;
        const auto* ram = static_cast<const uint8_t*>(core.retro_get_memory_data(RETRO_MEMORY_SYSTEM_RAM));
        if (!ram) return 0;
        constexpr size_t swap = std::endian::native == std::endian::little ? 1 : 0;
        for (size_t i = 0; i < count; ++i) out[i] = ram[(offset + i) ^ swap];
        return count;
    }

    size_t getSaveDataSize() const override { return loaded ? core.retro_get_memory_size(RETRO_MEMORY_SAVE_RAM) : 0; }
    bool exportSaveData(uint8_t* out,size_t cap) const override {
        size_t n=getSaveDataSize(); if (!n || !out || cap<n) return false;
        void* p=core.retro_get_memory_data(RETRO_MEMORY_SAVE_RAM); if (!p) return false;
        std::memcpy(out,p,n); return true;
    }
    bool importSaveData(const uint8_t* in,size_t n) override {
        size_t cap=getSaveDataSize();
        if (!in || !n || n>cap) return false;
        void* p=core.retro_get_memory_data(RETRO_MEMORY_SAVE_RAM); if (!p) return false;
        std::memset(p,0xff,cap); std::memcpy(p,in,n);
        slots[0].protect = false;
        return true;
    }
private:
    struct Slot {
        unsigned id; const char* name;
        std::vector<uint8_t> disk;
        bool protect=false; // never overwrite an unreadable/oversize prior save
    };
    void restore(Slot& s) {
        size_t n=core.retro_get_memory_size(s.id);
        auto* p=static_cast<uint8_t*>(core.retro_get_memory_data(s.id));
        if (!n || !p) return;
        FILE* f=std::fopen((dir+"/"+s.name).c_str(),"rb");
        if (!f) { if(errno!=ENOENT) s.protect=true; return; }
        std::vector<uint8_t> bytes(n+1); size_t used=std::fread(bytes.data(),1,bytes.size(),f);
        s.protect=!used || used>n || std::ferror(f) || (s.id==RETRO_MEMORY_RTC && used!=n);
        std::fclose(f);
        if (!s.protect) { bytes.resize(used); std::memcpy(p,bytes.data(),used); s.disk=std::move(bytes); }
        else if (cb.onLog) cb.onLog(2,"GX Wide: incompatible battery file retained",cb.userData);
    }
    void flush() {
        for(auto& s:slots) {
            if(s.protect) continue;
            size_t n=core.retro_get_memory_size(s.id);
            auto* p=static_cast<const uint8_t*>(core.retro_get_memory_data(s.id));
            if(!p || !n || n>1024*1024 || (s.disk.size()==n && !std::memcmp(s.disk.data(),p,n))) continue;
            // Leave an unchanged short SRAM image alone.
            if(!s.disk.empty() && s.disk.size()<n && !std::memcmp(s.disk.data(),p,s.disk.size())
                && std::all_of(p+s.disk.size(),p+n,[](uint8_t b){return b==0xff;})) continue;
            if(writeAtomic(dir+"/"+s.name,p,n)) s.disk.assign(p,p+n);
            else if(cb.onLog) cb.onLog(2,"GX Wide: could not flush battery file",cb.userData);
        }
    }
    void setTiming(const retro_system_av_info& av) {
        if(av.timing.sample_rate>4000 && av.timing.sample_rate<192000)
            rate=static_cast<uint32_t>(av.timing.sample_rate);
        if(av.timing.fps>45 && av.timing.fps<65 && cb.onLog) {
            char msg[40];
            std::snprintf(msg,sizeof msg,"gx-period-us=%d",int(1000000.0/av.timing.fps+0.5));
            cb.onLog(0,msg,cb.userData);
        }
    }
    static bool environment(unsigned cmd,void* data) {
        if (!self || !data) return false;
        auto& t=*self;
        switch(cmd) {
        case RETRO_ENVIRONMENT_SET_PIXEL_FORMAT: return *static_cast<retro_pixel_format*>(data)==RETRO_PIXEL_FORMAT_RGB565;
        case RETRO_ENVIRONMENT_GET_SAVE_DIRECTORY:
        case RETRO_ENVIRONMENT_GET_SYSTEM_DIRECTORY: *static_cast<const char**>(data)=t.dir.c_str(); return true;
        case RETRO_ENVIRONMENT_GET_VARIABLE_UPDATE: *static_cast<bool*>(data)=t.updated; t.updated=false; return true;
        case RETRO_ENVIRONMENT_GET_VARIABLE: {
            auto& v=*static_cast<retro_variable*>(data);
            v.value=nullptr; // GX reuses the same variable across options
            if(!v.key) return false;
            if(!std::strcmp(v.key,"genesis_plus_gx_wide_h40_extra_columns")) v.value=t.md && t.wide?"10":"0";
            if(!std::strcmp(v.key,"genesis_plus_gx_wide_h40_extra_columns_alpha")) v.value="100";
            if(!std::strcmp(v.key,"genesis_plus_gx_wide_gg_extra")) v.value=t.gg && t.wide?"enabled":"disabled";
            if(!std::strcmp(v.key,"genesis_plus_gx_wide_sound_samplerate")) v.value="48000";
            return v.value!=nullptr;
        }
        case RETRO_ENVIRONMENT_SET_SYSTEM_AV_INFO: t.setTiming(*static_cast<retro_system_av_info*>(data));return true;
        case RETRO_ENVIRONMENT_SET_GEOMETRY: return true;
        default: return false;
        }
    }
    static int16_t input(unsigned port,unsigned device,unsigned index,unsigned id) {
        if(!self || port || index || device!=RETRO_DEVICE_JOYPAD) return 0;
        uint32_t mask=0;
        switch(id) {
#define BUTTON(key) case RETRO_DEVICE_ID_JOYPAD_##key: mask=BTN_##key; break
            BUTTON(UP); BUTTON(DOWN); BUTTON(LEFT); BUTTON(RIGHT); BUTTON(START);
            BUTTON(X); BUTTON(Y); BUTTON(SELECT); BUTTON(A); BUTTON(B); BUTTON(L); BUTTON(R);
#undef BUTTON
            default: return 0;
        }
        return (self->buttons&mask)?1:0;
    }
    static size_t audio(const int16_t* p,size_t frames) {
        if(self && p && self->cb.onAudioSamples) self->cb.onAudioSamples(p,frames,self->rate,self->cb.userData);
        return frames;
    }
    static void video(const void* data,unsigned w,unsigned h,size_t pitch) {
        if(!self || !data || !w || w>512 || !h || h>480 || pitch<w*2 || pitch%2) return;
        auto& t=*self;
        unsigned top=0, step=h>240?2:1;
        if(t.gg && w==256 && h==192) {
            // Game Gear LCD uses the middle 144 lines of the SMS raster.
            top=24; h=144;
        }
        h/=step;
        for(unsigned y=0;y<h;++y) {
            auto row=reinterpret_cast<const uint16_t*>(static_cast<const uint8_t*>(data)+(top+y*step)*pitch);
            for(unsigned x=0;x<w;++x) {
                unsigned c=row[x], r=c>>11, g=(c>>5)&63, b=c&31;
                t.rgba[y*w+x]=0xff000000u|((b*255/31)<<16)|((g*255/63)<<8)|(r*255/31);
            }
        }
        RenderLayer plane{}; plane.kind=LayerKind::BackgroundMain;
        plane.colorBuffer={t.rgba.data(),w,h,w*4,PixelFormat::RGBA8888};
        LayeredVideoFrame scene{w,h,&plane,1,nullptr,0,1,1,1,1};
        if(t.cb.onLayeredFrame) t.cb.onLayeredFrame(scene,t.cb.userData);
    }

    Core core;
    HostCallbacks cb{};
    std::string dir, filename;
    std::array<Slot,1> slots{{{RETRO_MEMORY_SAVE_RAM,"battery.srm",{}}}};
    std::array<uint32_t,512*240> rgba{};
    bool loaded=false,md=false,gg=false,updated=false,wide=false;
    uint32_t rate=48000,buttons=0,frameCounter=0;
    static inline Sega* self=nullptr; // libretro core is one instance; host serializes runtime calls
};
}
BP_PLUGIN_EXPORT uint32_t bp_get_abi_version(){return bitprism::kRuntimeAbiVersion;}
BP_PLUGIN_EXPORT bitprism::IRuntime* bp_create_runtime(){return new Sega;}
BP_PLUGIN_EXPORT void bp_destroy_runtime(bitprism::IRuntime* r){delete r;}
