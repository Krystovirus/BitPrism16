#include "bitprism_runtime.h"

#include <array>
#include <cstdio>
#include <cstdint>
#include <cstring>
#include <string>

#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#else
#include <dlfcn.h>
#endif

namespace {

struct TfPointLight {
    float x;
    float y;
    float radius;
    float intensity;
    float r;
    float g;
    float b;
    int32_t castShadows;
};

struct TfFrameOut {
    uint32_t canvasWidth;
    uint32_t canvasHeight;

    uint32_t* bgRgba;
    uint8_t* bgMaterial;
    float bgScrollX;
    float bgScrollY;

    uint32_t* spritesRgba;
    int32_t hasSprites;

    uint32_t* foregroundRgba;
    int32_t hasForeground;

    uint32_t* hudRgba;
    int32_t hasHud;

    TfPointLight* lights;
    uint32_t lightCount;

    float ambientR;
    float ambientG;
    float ambientB;
    float ambientIntensity;

    int16_t* audioPcm;
    uint32_t audioFrames;
    uint32_t audioSampleRate;
};

struct TriforgeAotApi {
    void* lib = nullptr;

    uint32_t (*tf_get_abi_version)() = nullptr;
    intptr_t (*tf_create)() = nullptr;
    void     (*tf_destroy)(intptr_t) = nullptr;
    int32_t  (*tf_init)(intptr_t, const char*, int32_t, int32_t) = nullptr;
    int32_t  (*tf_load_game)(intptr_t, const uint8_t*, int32_t, const char*) = nullptr;
    int32_t  (*tf_run_frame)(intptr_t, uint32_t, int16_t, int16_t, TfFrameOut*) = nullptr;
    void     (*tf_reset)(intptr_t) = nullptr;
    void     (*tf_shutdown)(intptr_t) = nullptr;
    void     (*tf_set_option)(intptr_t, const char*, const char*) = nullptr;
    size_t   (*tf_get_memory_size)(intptr_t, uint32_t) = nullptr;
    size_t   (*tf_read_memory)(intptr_t, uint32_t, uint32_t, uint8_t*, size_t) = nullptr;
    size_t   (*tf_write_memory)(intptr_t, uint32_t, uint32_t, const uint8_t*, size_t) = nullptr;
    size_t   (*tf_get_save_size)(intptr_t) = nullptr;
    int32_t  (*tf_export_save)(intptr_t, uint8_t*, size_t) = nullptr;
    int32_t  (*tf_import_save)(intptr_t, const uint8_t*, size_t) = nullptr;

    bool loaded() const { return lib && tf_create && tf_run_frame; }
};

void* loadSymbol(void* lib, const char* name) {
#if defined(_WIN32)
    return reinterpret_cast<void*>(GetProcAddress(static_cast<HMODULE>(lib), name));
#else
    return dlsym(lib, name);
#endif
}

std::string siblingCorePath() {
#if defined(_WIN32)
    HMODULE self = nullptr;
    if (GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                           GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                           reinterpret_cast<LPCSTR>(&siblingCorePath), &self)) {
        char buf[MAX_PATH] = {};
        if (GetModuleFileNameA(self, buf, MAX_PATH) > 0) {
            std::string p(buf);
            const size_t slash = p.find_last_of("\\/");
            if (slash != std::string::npos) {
                return p.substr(0, slash + 1) + "triforge_aot_core.dll";
            }
        }
    }
    return "triforge_aot_core.dll";
#else
    Dl_info info{};
    if (dladdr(reinterpret_cast<const void*>(&siblingCorePath), &info) && info.dli_fname) {
        std::string p(info.dli_fname);
        const size_t slash = p.find_last_of('/');
        if (slash != std::string::npos) {
            return p.substr(0, slash + 1) + "libtriforge_aot_core.so";
        }
    }
    return "libtriforge_aot_core.so";
#endif
}

bool loadAotCore(TriforgeAotApi& api, std::string& outErr) {
    if (api.loaded()) return true;

    const std::string primary = siblingCorePath();
#if defined(_WIN32)
    api.lib = LoadLibraryA(primary.c_str());
    if (!api.lib) api.lib = LoadLibraryA("triforge_aot_core.dll");
    if (!api.lib) {
        outErr = "LoadLibraryA failed for " + primary;
        return false;
    }
#else
    api.lib = dlopen(primary.c_str(), RTLD_NOW | RTLD_LOCAL);
    if (!api.lib) api.lib = dlopen("libtriforge_aot_core.so", RTLD_NOW | RTLD_LOCAL);
    if (!api.lib) {
        const char* e = dlerror();
        outErr = std::string("dlopen failed for ") + primary + ": " + (e ? e : "unknown");
        return false;
    }
#endif

    #define BIND_TF(fn) \
        api.fn = reinterpret_cast<decltype(api.fn)>(loadSymbol(api.lib, #fn)); \
        if (!api.fn) { outErr = "Missing symbol in triforge_aot_core: " #fn; return false; }

    BIND_TF(tf_get_abi_version);
    BIND_TF(tf_create);
    BIND_TF(tf_destroy);
    BIND_TF(tf_init);
    BIND_TF(tf_load_game);
    BIND_TF(tf_run_frame);
    BIND_TF(tf_reset);
    BIND_TF(tf_shutdown);
    BIND_TF(tf_set_option);
    BIND_TF(tf_get_memory_size);
    BIND_TF(tf_read_memory);
    BIND_TF(tf_write_memory);
    BIND_TF(tf_get_save_size);
    BIND_TF(tf_export_save);
    BIND_TF(tf_import_save);

    #undef BIND_TF
    return true;
}

class TriforgeRuntime final : public bitprism::IRuntime {
public:
    ~TriforgeRuntime() override {
        shutdown();
    }

    bitprism::RuntimeInfo getInfo() const override {
        return bitprism::RuntimeInfo{
            "native_triforge",
            "Triforge Trilogy NativeAOT (ALttP / Zelda 1 / Zelda 2)",
            "1.10.1-aot-prism",
            bitprism::RuntimeType::NativePort,
            bitprism::CAP_WIDESCREEN |
            bitprism::CAP_HD_PACKS |
            bitprism::CAP_LAYERED_RENDER |
            bitprism::CAP_MODS_SUPPORTED |
            bitprism::CAP_MEMORY_ACCESS
        };
    }

    bool init(const bitprism::RuntimeConfig& config, const bitprism::HostCallbacks& callbacks) override {
        m_callbacks = callbacks;
        std::string err;
        if (!loadAotCore(m_api, err)) {
            logMsg(2, "TriforgeRuntime: %s", err.c_str());
            return false;
        }
        if (m_api.tf_get_abi_version() != bitprism::kRuntimeAbiVersion) {
            logMsg(2, "TriforgeRuntime: AOT ABI mismatch");
            return false;
        }
        m_handle = m_api.tf_create();
        if (!m_handle) {
            logMsg(2, "TriforgeRuntime: tf_create returned null");
            return false;
        }
        const int32_t ok = m_api.tf_init(
            m_handle,
            config.saveDir ? config.saveDir : "",
            config.enableWidescreen ? 1 : 0,
            config.dualScreenActive ? 1 : 0
        );
        logMsg(0, "TriforgeRuntime NativeAOT initialized (ok=%d)", ok);
        return ok != 0;
    }

    bool loadGame(const uint8_t* romData, size_t romSize, const char* romPath) override {
        if (!m_handle || !romData || romSize == 0) return false;
        const int32_t ok = m_api.tf_load_game(
            m_handle,
            romData,
            static_cast<int32_t>(romSize),
            romPath ? romPath : ""
        );
        if (ok == 0) {
            logMsg(2, "TriforgeRuntime: tf_load_game failed for %s (%zu bytes)",
                   romPath ? romPath : "<null>", romSize);
        } else {
            logMsg(0, "TriforgeRuntime: loaded native game from %s", romPath ? romPath : "<memory>");
        }
        return ok != 0;
    }

    void runFrame(const bitprism::InputState& input) override {
        if (!m_handle) return;

        TfFrameOut out{};
        if (!m_api.tf_run_frame(m_handle, input.buttons, input.leftStickX, input.leftStickY, &out)) {
            return;
        }

        if (m_callbacks.onLayeredFrame && out.canvasWidth > 0 && out.canvasHeight > 0 && out.bgRgba) {
            std::array<bitprism::RenderLayer, 4> layers{};
            uint32_t layerCount = 0;

            auto pushLayer = [&](bitprism::LayerKind kind, uint8_t hwIdx, int16_t zOrder,
                                 const uint32_t* rgba, const uint8_t* mat, float sx, float sy) {
                if (!rgba) return;
                bitprism::RenderLayer l{};
                l.kind              = kind;
                l.blendMode         = bitprism::LayerBlendMode::Alpha;
                l.hardwareIndex     = hwIdx;
                l.zOrder            = zOrder;
                l.scrollX           = sx;
                l.scrollY           = sy;
                l.colorBuffer.data   = rgba;
                l.colorBuffer.width  = out.canvasWidth;
                l.colorBuffer.height = out.canvasHeight;
                l.colorBuffer.pitch  = out.canvasWidth * sizeof(uint32_t);
                l.colorBuffer.format = bitprism::PixelFormat::RGBA8888;
                l.materialMask       = mat;
                l.materialMaskPitch  = mat ? out.canvasWidth : 0u;
                layers[layerCount++] = l;
            };

            pushLayer(bitprism::LayerKind::BackgroundMain, 0, 10, out.bgRgba, out.bgMaterial, out.bgScrollX, out.bgScrollY);
            if (out.hasSprites && out.spritesRgba) {
                pushLayer(bitprism::LayerKind::Sprites, 4, 20, out.spritesRgba, nullptr, 0.0f, 0.0f);
            }
            if (out.hasForeground && out.foregroundRgba) {
                pushLayer(bitprism::LayerKind::Foreground, 1, 30, out.foregroundRgba, nullptr, out.bgScrollX, out.bgScrollY);
            }
            if (out.hasHud && out.hudRgba) {
                pushLayer(bitprism::LayerKind::Hud, 2, 100, out.hudRgba, nullptr, 0.0f, 0.0f);
            }

            std::array<bitprism::PointLight2D, 16> lights{};
            const uint32_t lc = out.lightCount > 16u ? 16u : out.lightCount;
            for (uint32_t i = 0; i < lc; ++i) {
                lights[i] = bitprism::PointLight2D{
                    out.lights[i].x,
                    out.lights[i].y,
                    out.lights[i].radius,
                    out.lights[i].intensity,
                    out.lights[i].r,
                    out.lights[i].g,
                    out.lights[i].b,
                    out.lights[i].castShadows != 0
                };
            }

            bitprism::LayeredVideoFrame scene{};
            scene.canvasWidth      = out.canvasWidth;
            scene.canvasHeight     = out.canvasHeight;
            scene.layers           = layers.data();
            scene.layerCount       = layerCount;
            scene.lights           = lc ? lights.data() : nullptr;
            scene.lightCount       = lc;
            scene.ambientR         = out.ambientR;
            scene.ambientG         = out.ambientG;
            scene.ambientB         = out.ambientB;
            scene.ambientIntensity = out.ambientIntensity;

            m_callbacks.onLayeredFrame(scene, m_callbacks.userData);
        }

        if (m_callbacks.onAudioSamples && out.audioPcm && out.audioFrames > 0) {
            m_callbacks.onAudioSamples(out.audioPcm, out.audioFrames, out.audioSampleRate, m_callbacks.userData);
        }
    }

    void reset() override {
        if (m_handle) m_api.tf_reset(m_handle);
    }

    void shutdown() override {
        if (m_handle) {
            m_api.tf_shutdown(m_handle);
            m_api.tf_destroy(m_handle);
            m_handle = 0;
        }
    }

    void setOption(const char* key, const char* value) override {
        if (m_handle && key && value) {
            m_api.tf_set_option(m_handle, key, value);
        }
    }

    size_t getMemorySize(bitprism::MemoryDomain domain) const override {
        return m_handle ? m_api.tf_get_memory_size(m_handle, static_cast<uint32_t>(domain)) : 0u;
    }

    size_t readMemory(bitprism::MemoryDomain domain, uint32_t address,
                      uint8_t* outBuffer, size_t size) const override {
        return (m_handle && outBuffer && size > 0)
            ? m_api.tf_read_memory(m_handle, static_cast<uint32_t>(domain), address, outBuffer, size)
            : 0u;
    }

    size_t writeMemory(bitprism::MemoryDomain domain, uint32_t address,
                       const uint8_t* inBuffer, size_t size) override {
        return (m_handle && inBuffer && size > 0)
            ? m_api.tf_write_memory(m_handle, static_cast<uint32_t>(domain), address, inBuffer, size)
            : 0u;
    }

    size_t getSaveDataSize() const override {
        return m_handle ? m_api.tf_get_save_size(m_handle) : 0u;
    }

    bool exportSaveData(uint8_t* outBuffer, size_t maxSize) const override {
        return (m_handle && outBuffer && maxSize > 0)
            ? (m_api.tf_export_save(m_handle, outBuffer, maxSize) != 0)
            : false;
    }

    bool importSaveData(const uint8_t* inBuffer, size_t size) override {
        return (m_handle && inBuffer && size > 0)
            ? (m_api.tf_import_save(m_handle, inBuffer, size) != 0)
            : false;
    }

private:
    template <typename... Args>
    void logMsg(int level, const char* fmt, Args... args) {
        if (!m_callbacks.onLog || !fmt) return;
        if constexpr (sizeof...(Args) == 0) {
            m_callbacks.onLog(level, fmt, m_callbacks.userData);
        } else {
            char buf[512];
            std::snprintf(buf, sizeof(buf), fmt, args...);
            m_callbacks.onLog(level, buf, m_callbacks.userData);
        }
    }

    TriforgeAotApi m_api{};
    intptr_t m_handle = 0;
    bitprism::HostCallbacks m_callbacks{};
};

} // namespace

BP_PLUGIN_EXPORT uint32_t bp_get_abi_version() {
    return bitprism::kRuntimeAbiVersion;
}

BP_PLUGIN_EXPORT bitprism::IRuntime* bp_create_runtime() {
    return new TriforgeRuntime();
}

BP_PLUGIN_EXPORT void bp_destroy_runtime(bitprism::IRuntime* instance) {
    delete instance;
}
