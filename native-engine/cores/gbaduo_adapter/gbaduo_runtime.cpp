// BitPrism frontend for the separately built gba-duo v1.9.5 libretro core.
// The emulator, profile workers and both pictures come from that core.
#include "bitprism_secondary_frame.h"
#include <libretro.h>
#include "duo_layers.h"
#include "duo_slot.h"
#include <algorithm>
#include <array>
#include <cctype>
#include <cstdio>
#include <cstring>
#include <dlfcn.h>
#include <string>
#include <vector>
#include <unistd.h>

namespace {
using namespace bitprism;

#define CORE_API(F) F(retro_api_version) F(retro_init) F(retro_deinit) \
 F(retro_set_environment) F(retro_set_video_refresh) F(retro_set_audio_sample) \
 F(retro_set_audio_sample_batch) F(retro_set_input_state) F(retro_set_input_poll) \
 F(retro_load_game) F(retro_unload_game) F(retro_run) F(retro_reset) F(retro_serialize_size) F(retro_serialize) F(retro_unserialize) \
 F(retro_get_memory_data) F(retro_get_memory_size) F(retro_get_system_av_info)
struct Core {
    void* so = nullptr;
#define DECLARE(f) decltype(&::f) f = nullptr;
    CORE_API(DECLARE)
#undef DECLARE
    // Stock v1.9.5 read-only observation of its own SHOWN_* selection.
    int (*shown)(bool*) = nullptr;
    unsigned (*companionKind)() = nullptr; // optional true title / map metadata from fork bridge
    void (*tap)(bool)=nullptr;
    const uint32_t* (*planes)(unsigned,unsigned)=nullptr;
    bool open() {
        so = dlopen("libgbaduo_core.so", RTLD_NOW | RTLD_LOCAL);
        if (!so) return false;
#define RESOLVE(f) if (!(f = reinterpret_cast<decltype(f)>(dlsym(so, #f)))) return false;
        CORE_API(RESOLVE)
#undef RESOLVE
        shown = reinterpret_cast<decltype(shown)>(dlsym(so, "retro_gbads_test_shown"));
        companionKind = reinterpret_cast<decltype(companionKind)>(dlsym(so, "retro_gbads_companion_kind"));
        tap=reinterpret_cast<decltype(tap)>(dlsym(so,"retro_bp_enable_tap"));
        planes=reinterpret_cast<decltype(planes)>(dlsym(so,"retro_bp_planes_v1"));
        return shown && retro_api_version() == RETRO_API_VERSION;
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

class GbaDuo final : public IRuntime {
public:
    RuntimeInfo getInfo() const override {
        return {"gbaduo", "gba-duo (mGBA)", "1.0.1", RuntimeType::Emulator, CAP_SECONDARY_FRAME};
    }
    bool init(const RuntimeConfig& config, const HostCallbacks& host) override {
        if (self) return false;
        cb = host;
        dir = config.saveDir ? config.saveDir : "";
        dual = config.dualScreenActive;
        if (dir.empty() || !core.open()) {
            const char* error = dlerror();
            if (cb.onLog) cb.onLog(2, error ? error : "gba-duo: missing core or save directory", cb.userData);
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
        if (!path || path[0] != '/' || self != this || loaded) return false;
        std::string name(path);
        auto dot = name.find_last_of('.');
        if (dot == std::string::npos) return false;
        auto ext = name.substr(dot);
        std::transform(ext.begin(),ext.end(),ext.begin(),[](unsigned char c){return std::tolower(c);});
        if (ext != ".gb" && ext != ".gbc" && ext != ".gba") return false;
        gb = ext != ".gba";
        if(gb) {
            FILE* f=std::fopen((dir+"/palette.txt").c_str(),"rb");
            if(f) {
                char name[16]{};
                if(std::fgets(name,sizeof(name),f) && (!std::strcmp(name,"dmg") ||
                    !std::strcmp(name,"pocket") || !std::strcmp(name,"sgb"))) palette=name;
                std::fclose(f);
            }
        }
        retro_game_info game{}; game.path = path;
        if (!(loaded = core.retro_load_game(&game))) return false;
        retro_system_av_info av{}; core.retro_get_system_av_info(&av);
        rate = static_cast<uint32_t>(av.timing.sample_rate);
        // restore before core_attach_save on the first frame; allow a shorter GBA save during auto-detection
        for (auto& slot : slots) restore(slot);
        return true;
    }
    void runFrame(const InputState& in) override {
        if (!loaded) return;
        buttons = in.buttons;
        core.retro_run();
        if (++frameCounter % 300 == 0) flush();
    }
    void reset() override { if (loaded) { core.retro_reset(); clearSecond(); } }
    void shutdown() override {
        if (self != this) return;
        if (loaded) { if(frameCounter) flush(); core.retro_unload_game(); loaded = false; }
        core.retro_deinit(); core.close(); self = nullptr;
        clearSecond();
    }
    ~GbaDuo() override { shutdown(); }
    bool stateAction(bool save,int slot) {
        if (!loaded || slot<1 || slot>3 || !frameCounter) return false;
        const auto n=core.retro_serialize_size();
        if(!n || n>duo::limit)return false;
        duo::SlotFile file(n);
        auto path=dir+"/duo-slot-"+std::to_string(slot)+".bps";
        if(save) {
            if(!core.retro_serialize(file.body(),n)) return false;
            file.seal();
            return writeAtomic(path,file.data.data(),file.data.size());
        }
        if(!file.read(std::fopen(path.c_str(),"rb")))return false;
        if(!core.retro_unserialize(file.body(),n))return false;
        clearSecond();
        return true;
    }
    void setOption(const char* key,const char* val) override {
        if (!key || !val) return;
        if (!std::strcmp(key,"duo_layers")){
            enhanced=*val=='1';
            if(core.tap)core.tap(enhanced);
            return;
        }
        if(!std::strcmp(key,"duo_water")){
            water=*val>='0'&&*val<='3'?*val-'0':-1;
            return;
        }
        if(!std::strcmp(key,"save_state_slot")||!std::strcmp(key,"load_state_slot")){
            bool success=stateAction(*key=='s',val[0] && !val[1]?val[0]-'0':-1);
            if(cb.onLog)cb.onLog(success?0:2,success?"duo-slot-ok":"duo-slot-error",cb.userData);
            return;
        }
        if (key && val && !std::strcmp(key,"dual_screen_active")) {
            bool enabled = !std::strcmp(val,"true") || !std::strcmp(val,"1");
            if (enabled != dual) { dual = enabled; updated = true; if (!dual) clearSecond(); }
        } else if (key && val && !std::strcmp(key,"widescreen_mode")) {
            const char* mode = !std::strcmp(val,"extended") ? "16:9" :
                               !std::strcmp(val,"4_3") ? "disabled" : "auto";
            if (std::strcmp(wideMode,mode)) { wideMode=mode; updated=true; }
        }
    }
    size_t getSaveDataSize() const override { return loaded ? core.retro_get_memory_size(RETRO_MEMORY_SAVE_RAM) : 0; }
    bool exportSaveData(uint8_t* out,size_t cap) const override {
        size_t n=getSaveDataSize(); if (!n || !out || cap<n) return false;
        void* p=core.retro_get_memory_data(RETRO_MEMORY_SAVE_RAM); if (!p) return false;
        std::memcpy(out,p,n); return true;
    }
    bool importSaveData(const uint8_t* in,size_t n) override {
        size_t cap=getSaveDataSize();
        if (!in || !n || n>cap || (gb && n!=cap)) return false;
        void* p=core.retro_get_memory_data(RETRO_MEMORY_SAVE_RAM); if (!p) return false;
        std::memset(p,0xff,cap); std::memcpy(p,in,n);
        slots[0].protect = false;
        return true;
    }
    BpSecondaryFrameV1 secondary() const {
        return {generation, secondaryArgb.empty()?0u:480u, secondaryArgb.empty()?0u:320u,
                secondaryArgb.empty()?nullptr:secondaryArgb.data()};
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
        else if (cb.onLog) cb.onLog(2,"gba-duo: incompatible battery file retained",cb.userData);
    }
    void flush() {
        for(auto& s:slots) {
            if(s.protect) continue;
            size_t n=core.retro_get_memory_size(s.id);
            auto* p=static_cast<const uint8_t*>(core.retro_get_memory_data(s.id));
            if(!p || !n || n>1024*1024 || (s.disk.size()==n && !std::memcmp(s.disk.data(),p,n))) continue;
            // Do not inflate a previous short GBA save during flash auto-detection.
            if(!s.disk.empty() && s.disk.size()<n && !std::memcmp(s.disk.data(),p,s.disk.size())
                && std::all_of(p+s.disk.size(),p+n,[](uint8_t b){return b==0xff;})) continue;
            if(writeAtomic(dir+"/"+s.name,p,n)) s.disk.assign(p,p+n);
            else if(cb.onLog) cb.onLog(2,"gba-duo: could not flush battery file",cb.userData);
        }
    }
    void clearSecond() { if(!secondaryArgb.empty()){ secondaryArgb.clear(); ++generation; } }
    static bool environment(unsigned cmd,void* data) {
        if (!self || !data) return false;
        auto& t=*self;
        switch(cmd) {
        case RETRO_ENVIRONMENT_SET_PIXEL_FORMAT: return *static_cast<retro_pixel_format*>(data)==RETRO_PIXEL_FORMAT_XRGB8888;
        case RETRO_ENVIRONMENT_GET_SAVE_DIRECTORY:
        case RETRO_ENVIRONMENT_GET_SYSTEM_DIRECTORY: *static_cast<const char**>(data)=t.dir.c_str(); return true;
        case RETRO_ENVIRONMENT_GET_VARIABLE_UPDATE: *static_cast<bool*>(data)=t.updated; t.updated=false; return true;
        case RETRO_ENVIRONMENT_GET_VARIABLE: {
            auto& v=*static_cast<retro_variable*>(data); if(!v.key) return false;
            if(!std::strcmp(v.key,"bp_gb_palette")) v.value=t.palette.c_str();
            else if(!std::strcmp(v.key,"gbads_second_screen")) v.value=t.dual?"enabled":"disabled";
            else if(!std::strcmp(v.key,"gbads_views")) v.value="enabled";
            else if(!std::strcmp(v.key,"gbads_wide_view")) v.value=t.wideMode;
            else if(!std::strcmp(v.key,"gbads_screens")) v.value="game_top";
            else return false;
            return true;
        }
        case RETRO_ENVIRONMENT_GET_VIDEO_VIEWS_STATUS:
            *static_cast<unsigned*>(data)=RETRO_VIDEO_VIEWS_STATUS_PRESENTS; return true;
        case RETRO_ENVIRONMENT_SET_VIDEO_VIEWS: {
            const auto& v=*static_cast<retro_video_views*>(data);
            t.haveViews=false;
            if(!v.num_views) return true;
            if(v.num_views!=2 || !v.views || v.views[0].screen>1 || v.views[1].screen>1 ||
               v.views[0].screen==v.views[1].screen) return false;
            for(unsigned i=0;i<2;++i) t.views[v.views[i].screen]=v.views[i];
            t.haveViews=true; return true;
        }
        case RETRO_ENVIRONMENT_SET_GEOMETRY: return true;
        case RETRO_ENVIRONMENT_SET_SYSTEM_AV_INFO: {
            double r=static_cast<const retro_system_av_info*>(data)->timing.sample_rate;
            if(!(r>=4000 && r<=384000)) return false;
            t.rate=static_cast<uint32_t>(r); return true;
        }
        default: return false;
        }
    }
    static int16_t input(unsigned port,unsigned device,unsigned index,unsigned id) {
        if(!self || port || index || device!=RETRO_DEVICE_JOYPAD) return 0;
        uint32_t mask=0;
        switch(id) {
#define BUTTON(key) case RETRO_DEVICE_ID_JOYPAD_##key: mask=BTN_##key; break
            BUTTON(UP); BUTTON(DOWN); BUTTON(LEFT); BUTTON(RIGHT); BUTTON(START);
            BUTTON(SELECT); BUTTON(A); BUTTON(B); BUTTON(L); BUTTON(R);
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
        if(!self || !data || (w!=480 && w!=512 && w!=568) || h!=640 || pitch<w*4 || pitch%4 || !self->haveViews) return;
        for(auto& r:self->views)
            if(r.width>w || r.height>h || !r.width || !r.height || r.x>w-r.width || r.y>h-r.height) return;
        if(self->views[1].width!=480 || self->views[1].height!=320) return;
        const auto& game=self->views[0];
        const bool gbWide=self->gb && game.width==512 && game.height==288;
        const bool narrow=game.width==480 && game.height==320;
        const bool gbaWide=!self->gb && game.width==568 && game.height==320;
        if(!(gbWide || narrow || gbaWide)) return;
        auto* pixels=static_cast<const uint32_t*>(data);
        auto& t=*self;
        auto& r=t.views[0];
        // Exact 2x source pixels; the core's view geometry is the authority.
        // GBA 284x160 and GB/CGB 256x144 include native PPU margins.
        // Narrow GB/CGB stay centered at 160x144 inside the 480x320 view.
        uint32_t sw=t.gb?(gbWide?256u:160u):r.width/2, sh=t.gb?144:160;
        size_t stride=pitch/4, start=(r.y+(r.height-sh*2)/2)*stride+r.x+(r.width-sw*2)/2;
        for(uint32_t y=0;y<sh;++y) for(uint32_t x=0;x<sw;++x) {
            uint32_t c=pixels[start+2*y*stride+2*x];
            t.rgba[y*sw+x]=0xff000000u|((c&0xff)<<16)|(c&0xff00)|((c>>16)&0xff);
        }
        RenderLayer layers[6]{};
        const auto* raw=(t.enhanced && t.core.planes)?t.core.planes(sw,sh):nullptr;
        if(raw){
            t.layers.build(raw,t.rgba.data(),sw*sh,t.gb,t.water);
            for(unsigned k=0;k<6;k++){
                layers[k].kind=static_cast<LayerKind>(k);
                layers[k].zOrder=static_cast<int16_t>(10*k);
                layers[k].colorBuffer={t.layers.pixels[k].data(),sw,sh,sw*4,PixelFormat::RGBA8888};
            }
            layers[1].materialMask=t.layers.material.data();
            layers[1].materialMaskPitch=sw;
            LayeredVideoFrame scene{sw,sh,layers,6,nullptr,0,1,1,1,1};
            if(t.cb.onLayeredFrame) t.cb.onLayeredFrame(scene,t.cb.userData);
        } else {
        RenderLayer plane{}; plane.kind=LayerKind::BackgroundMain;
        plane.colorBuffer={t.rgba.data(),sw,sh,sw*4,PixelFormat::RGBA8888};
        LayeredVideoFrame scene{sw,sh,&plane,1,nullptr,0,1,1,1,1};
        if(t.cb.onLayeredFrame) t.cb.onLayeredFrame(scene,t.cb.userData);
        }
        // A fork-exported kind distinguishes an actual captured title picture
        // from the idle solid fill. Only publish genuine content, not fake maps.
        // Old core builds retain the original SHOWN_COMBAT/HUD/MAP semantics.
        bool dim=false;
        int kind=t.dual?(t.core.companionKind?static_cast<int>(t.core.companionKind()):t.core.shown(&dim)):0;
        if(kind<1 || kind>(t.core.companionKind?4:3)) {t.clearSecond(); return;}
        auto& second=t.views[1];
        bool dirty=t.secondaryArgb.empty();
        t.secondaryArgb.resize(480*320);
        for(unsigned y=0;y<320;++y) {
            auto* row=pixels+(second.y+y)*stride+second.x;
            for(unsigned x=0;x<480;++x){
                auto& out=t.secondaryArgb[y*480+x]; uint32_t c=0xff000000u|row[x];
                dirty|=(out!=c); out=c;
            }
        }
        if(dirty) ++t.generation;
    }

    Core core;
    HostCallbacks cb{};
    std::string dir, palette="gbc";
    bool enhanced=false;
    int water=-1;
    duo::Layers layers;
    std::array<Slot,2> slots{{{RETRO_MEMORY_SAVE_RAM,"battery.sav",{}},{RETRO_MEMORY_RTC,"battery.rtc",{}}}};
    std::array<uint32_t,284*160> rgba{};
    const char* wideMode="auto";
    std::vector<uint32_t> secondaryArgb;
    std::array<retro_video_view,2> views{};
    bool loaded=false,dual=false,gb=false,updated=false,haveViews=false;
    uint32_t rate=32768,buttons=0,frameCounter=0,generation=1;
    static inline GbaDuo* self=nullptr; // libretro core is one instance; host serializes runtime calls
};
}
BP_PLUGIN_EXPORT uint32_t bp_get_abi_version(){return bitprism::kRuntimeAbiVersion;}
BP_PLUGIN_EXPORT bitprism::IRuntime* bp_create_runtime(){return new GbaDuo;}
BP_PLUGIN_EXPORT void bp_destroy_runtime(bitprism::IRuntime* r){delete r;}
BP_PLUGIN_EXPORT bool bp_get_secondary_frame_v1(bitprism::IRuntime* r,BpSecondaryFrameV1* out){
    if(!r || !out) return false;
    *out=static_cast<GbaDuo*>(r)->secondary(); return true;
}
