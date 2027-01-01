#include "audio/prism_audio.h"
#include "firmware_launch_diagnostics.h"
#include "bitprism_runtime.h"
#include "render/prism_vulkan.h"
#include "router/runtime_router.h"
#include "router/runtime_option_queue.h"
#include "router/secondary_mailbox.h"
#include <array>

#include <android/asset_manager_jni.h>
#include <android/log.h>
#include <android/native_window_jni.h>
#include <jni.h>

#include <atomic>
#include <chrono>
#include <cstring>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#define JNI_LOGI(...) __android_log_print(ANDROID_LOG_INFO,  "BitPrismJNI", __VA_ARGS__)
#define JNI_LOGE(...) __android_log_print(ANDROID_LOG_ERROR, "BitPrismJNI", __VA_ARGS__)

namespace {

struct EngineState {
    bitprism::RuntimeRouter router;
    bitprism::render::PrismVulkanCompositor compositor;
    bitprism::audio::PrismAudioEngine audio;

    std::mutex runtimeMutex;
    bitprism::RuntimeOptionQueue runtimeOptions;
    bitprism::FirmwareLaunchDiagnostics firmwareDiagnostic;
    bitprism::SecondaryMailbox secondary;
    // Handheld's one composed plane is copied synchronously from its callback.
    // GPU submission occurs outside runtimeMutex. Only the game thread uses it.
    std::array<uint32_t,284*160> handheldPixels{};
    uint32_t handheldWidth=0, handheldHeight=0;
    std::atomic<uint32_t> handheldPrimarySize{0};
    std::atomic<int> handheldWideMode{0}; // 0 auto/marker, 1 explicit preview, 2 original
    std::thread gameThread;
    std::atomic<bool> running{false};
    std::atomic<bool> surfaceAttached{false};

    std::atomic<uint32_t> buttons{0};
    std::atomic<int16_t> stickX{0};
    std::atomic<int16_t> stickY{0};

    ANativeWindow* activeWindow = nullptr;
};

EngineState g_engine;

void onLayeredFrameBridge(const bitprism::LayeredVideoFrame& scene, void* userData) {
    auto* eng = static_cast<EngineState*>(userData);
    if (!eng) return;
    if (eng->compositor.settings().handheldSession.load(std::memory_order_relaxed)) {
        if(scene.layerCount!=1 || !scene.layers) return;
        const auto& f=scene.layers[0].colorBuffer;
        if(!f.data || !f.width || !f.height || f.width>284 || f.height>160 ||
           f.pitch<f.width*4 || f.format!=bitprism::PixelFormat::RGBA8888) return;
        for(uint32_t y=0;y<f.height;++y)
            std::memcpy(eng->handheldPixels.data()+y*f.width,
                        static_cast<const uint8_t*>(f.data)+size_t(y)*f.pitch,f.width*4);
        eng->handheldWidth=f.width;eng->handheldHeight=f.height;
        eng->handheldPrimarySize.store((f.width<<16)|f.height,std::memory_order_release);
    } else if (eng->surfaceAttached.load(std::memory_order_relaxed)) {
        eng->compositor.renderLayeredFrame(scene);
    }
}

void onAudioBridge(const int16_t* pcm, size_t frames, uint32_t sampleRate, void* userData) {
    auto* eng = static_cast<EngineState*>(userData);
    if (eng) {
        eng->audio.pushSamples(pcm, frames, sampleRate);
    }
}

void onLogBridge(int level, const char* msg, void* userData) {
    if (msg && userData) {
        const size_t n = strnlen(msg, 257);
        if (n <= 256) static_cast<EngineState*>(userData)->firmwareDiagnostic.record({msg,n});
    }
    __android_log_print(level >= 2 ? ANDROID_LOG_ERROR : ANDROID_LOG_INFO, "BitPrismCore", "%s", msg ? msg : "");
}

std::string jstringToStd(JNIEnv* env, jstring s) {
    if (!s) return {};
    const char* raw = env->GetStringUTFChars(s, nullptr);
    std::string out(raw ? raw : "");
    if (raw) env->ReleaseStringUTFChars(s, raw);
    return out;
}

// Only atomic host settings here. Runtime callbacks are applied by the frame
// consumer under runtimeMutex, never while the queue mutex is held.
void applyHostOption(const std::string& k, const std::string& v) {
    auto& st = g_engine.compositor.settings();

    if (k == "preset") {
        if (v == "pure")     st.presetMode.store(0u, std::memory_order_relaxed);
        else if (v == "balanced") st.presetMode.store(1u, std::memory_order_relaxed);
        else                 st.presetMode.store(2u, std::memory_order_relaxed);
    } else if (k == "pbr_normals") {
        st.enablePbrNormals.store(v == "1" || v == "true", std::memory_order_relaxed);
    } else if (k == "radiance_gi") {
        st.enableRadianceGi.store(v == "1" || v == "true", std::memory_order_relaxed);
    } else if (k == "water_ssr") {
        st.enableWaterSsr.store(v == "1" || v == "true", std::memory_order_relaxed);
    } else if (k == "dual_screen_active") {
        st.dualScreenActive.store(v == "1" || v == "true", std::memory_order_relaxed);
    } else if (k == "audio_muted") {
        g_engine.audio.setMuted(v == "1" || v == "true");
    }
}

void applyQueuedOptions(bitprism::IRuntime& rt, bitprism::RuntimeOptionQueue::Epoch epoch) {
    for (const auto& option : g_engine.runtimeOptions.take(epoch)) {
        applyHostOption(option.key,option.value);
        rt.setOption(option.key.c_str(),option.value.c_str());
        JNI_LOGI("Applied deferred runtime preference %s=%s", option.key.c_str(),option.value.c_str());
    }
}

void stopSessionLocked() {
    // Reject late UI preference requests before joining/unloading an old core.
    g_engine.runtimeOptions.close();
    g_engine.secondary.invalidate(false);
    g_engine.running.store(false, std::memory_order_release);
    if (g_engine.gameThread.joinable()) {
        g_engine.gameThread.join();
    }
    g_engine.audio.stop();
    std::lock_guard<std::mutex> lock(g_engine.runtimeMutex);
    g_engine.router.unload();
    g_engine.compositor.settings().handheldSession.store(false, std::memory_order_relaxed);
    g_engine.handheldWidth=0; g_engine.handheldHeight=0;
    g_engine.handheldPrimarySize.store(0,std::memory_order_release);
    g_engine.handheldWideMode.store(0,std::memory_order_relaxed);
}

} // namespace

extern "C" {

JNIEXPORT jboolean JNICALL
Java_com_bitprism16_bridge_NativeEngine_nativeInitRenderer(
        JNIEnv* env, jobject /*thiz*/, jobject assetManagerObj,
        jboolean useCustomDriver, jstring hookLibDir, jstring customDriverDir, jstring customDriverName) {
    AAssetManager* mgr = AAssetManager_fromJava(env, assetManagerObj);
    bitprism::render::CustomDriverConfig cfg{};
    cfg.useCustomDriver  = (useCustomDriver == JNI_TRUE);
    cfg.hookLibDir       = jstringToStd(env, hookLibDir);
    cfg.customDriverDir  = jstringToStd(env, customDriverDir);
    cfg.customDriverName = jstringToStd(env, customDriverName);
    return g_engine.compositor.init(mgr, cfg) ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL
Java_com_bitprism16_bridge_NativeEngine_nativeAttachSurface(JNIEnv* env, jobject /*thiz*/, jobject surface) {
    if (!surface) return JNI_FALSE;
    ANativeWindow* win = ANativeWindow_fromSurface(env, surface);
    if (!win) return JNI_FALSE;

    if (g_engine.activeWindow) {
        g_engine.compositor.detachWindow();
        ANativeWindow_release(g_engine.activeWindow);
        g_engine.activeWindow = nullptr;
    }
    g_engine.activeWindow = win;
    const bool ok = g_engine.compositor.attachWindow(win);
    g_engine.surfaceAttached.store(ok, std::memory_order_release);
    return ok ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT void JNICALL
Java_com_bitprism16_bridge_NativeEngine_nativeResizeSurface(JNIEnv* /*env*/, jobject /*thiz*/, jint width, jint height) {
    g_engine.compositor.resize(static_cast<uint32_t>(width), static_cast<uint32_t>(height));
}

JNIEXPORT void JNICALL
Java_com_bitprism16_bridge_NativeEngine_nativeDetachSurface(JNIEnv* /*env*/, jobject /*thiz*/) {
    g_engine.surfaceAttached.store(false, std::memory_order_release);
    g_engine.compositor.detachWindow();
    if (g_engine.activeWindow) {
        ANativeWindow_release(g_engine.activeWindow);
        g_engine.activeWindow = nullptr;
    }
}

JNIEXPORT jboolean JNICALL
Java_com_bitprism16_bridge_NativeEngine_nativeLaunchSession(
        JNIEnv* env, jobject /*thiz*/, jstring pluginSoPath, jbyteArray romBytes,
        jstring romPath, jstring saveDir, jboolean dualScreenActive) {
    stopSessionLocked();
    bitprism::FirmwareLaunchDiagnostics::Capture capture(g_engine.firmwareDiagnostic);

    const std::string soPath   = jstringToStd(env, pluginSoPath);
    const std::string rPath    = jstringToStd(env, romPath);
    const std::string sDir     = jstringToStd(env, saveDir);

    std::vector<uint8_t> romBuf;
    if (romBytes) {
        const jsize len = env->GetArrayLength(romBytes);
        romBuf.resize(static_cast<size_t>(len));
        env->GetByteArrayRegion(romBytes, 0, len, reinterpret_cast<jbyte*>(romBuf.data()));
    } else {
        romBuf = {0x42, 0x50, 0x31, 0x36};
    }

    {
        std::lock_guard<std::mutex> lock(g_engine.runtimeMutex);
        if (!g_engine.router.loadPlugin(soPath)) {
            JNI_LOGE("Failed to load plugin %s: %s", soPath.c_str(), g_engine.router.lastError().c_str());
            return JNI_FALSE;
        }
        bitprism::IRuntime* rt = g_engine.router.getRuntime();
        bitprism::RuntimeConfig cfg{};
        cfg.saveDir           = sDir.c_str();
        cfg.hdPackDir         = "";
        cfg.profileJson       = "";
        cfg.targetAspectRatio = 16.0f / 9.0f;
        cfg.enableWidescreen  = true;
        cfg.dualScreenActive  = (dualScreenActive == JNI_TRUE);

        bitprism::HostCallbacks cbs{};
        cbs.onLayeredFrame = &onLayeredFrameBridge;
        cbs.onAudioSamples = &onAudioBridge;
        cbs.onLog          = &onLogBridge;
        cbs.userData       = &g_engine;

        if (!rt->init(cfg, cbs) || !rt->loadGame(romBuf.data(), romBuf.size(), rPath.c_str())) {
            JNI_LOGE("Plugin init/loadGame failed");
            g_engine.router.unload();
            return JNI_FALSE;
        }
        const char* id = rt->getInfo().id;
        g_engine.compositor.settings().handheldSession.store(id && std::strcmp(id, "gbaduo") == 0, std::memory_order_relaxed);
    }

    g_engine.compositor.settings().dualScreenActive.store(dualScreenActive == JNI_TRUE, std::memory_order_relaxed);
    g_engine.secondary.invalidate(dualScreenActive == JNI_TRUE && g_engine.compositor.settings().handheldSession.load(std::memory_order_relaxed));
    g_engine.audio.start();
    // Only the non-handheld route uses the new preference queue. Handheld
    // retains its established atomics/mailbox for live dual view and Wide.
    const auto optionEpoch = g_engine.compositor.settings().handheldSession.load(std::memory_order_relaxed)
        ? bitprism::RuntimeOptionQueue::Epoch{0} : g_engine.runtimeOptions.open();
    g_engine.running.store(true, std::memory_order_release);

    g_engine.gameThread = std::thread([optionEpoch]() {
        using clock = std::chrono::steady_clock;
        constexpr auto kFrameDur = std::chrono::microseconds(16667);
        uint64_t appliedEpoch=0;
        int appliedWide=-1;
        uint32_t localGeneration=0;
        bool handheld=g_engine.compositor.settings().handheldSession.load(std::memory_order_relaxed);
        while (g_engine.running.load(std::memory_order_acquire)) {
            const auto t0 = clock::now();
            bitprism::InputState inp{};
            inp.buttons    = g_engine.buttons.load(std::memory_order_relaxed);
            inp.leftStickX = g_engine.stickX.load(std::memory_order_relaxed);
            inp.leftStickY = g_engine.stickY.load(std::memory_order_relaxed);

            {
                std::lock_guard<std::mutex> lock(g_engine.runtimeMutex);
                if (auto* rt = g_engine.router.getRuntime()) {
                    if (!handheld) applyQueuedOptions(*rt, optionEpoch);
                    auto route=g_engine.secondary.route();
                    bool routeChanged=handheld && route.epoch!=appliedEpoch;
                    if(routeChanged) {
                        rt->setOption("dual_screen_active",route.enabled?"1":"0");
                        appliedEpoch=route.epoch;
                    }
                    if(handheld) {
                        int mode=g_engine.handheldWideMode.load(std::memory_order_relaxed);
                        if(mode!=appliedWide) {
                            rt->setOption("widescreen_mode",mode==1?"extended":mode==2?"4_3":"auto");
                            appliedWide=mode;
                        }
                    }
                    g_engine.handheldWidth=0;
                    rt->runFrame(inp);
                    if(handheld && route.enabled) {
                        BpSecondaryFrameV1 frame{};
                        if(g_engine.router.secondaryFrame(frame) &&
                           (routeChanged || frame.generation!=localGeneration)) {
                            localGeneration=frame.generation;
                            g_engine.secondary.publish(route,frame);
                        }
                    }
                }
            }
            // Never hold the runtime lock or mailbox during the potentially
            // expensive Vulkan pass; publish the companion before rendering.
            if(handheld && g_engine.handheldWidth && g_engine.surfaceAttached.load(std::memory_order_relaxed)) {
                using namespace bitprism;
                uint32_t w=g_engine.handheldWidth,h=g_engine.handheldHeight;
                RenderLayer plane{}; plane.kind=LayerKind::BackgroundMain;
                plane.colorBuffer={g_engine.handheldPixels.data(),w,h,w*4,PixelFormat::RGBA8888};
                LayeredVideoFrame scene{w,h,&plane,1,nullptr,0,1,1,1,1};
                g_engine.compositor.renderLayeredFrame(scene);
            }
            const auto elapsed = clock::now() - t0;
            if (elapsed < kFrameDur) {
                std::this_thread::sleep_for(kFrameDur - elapsed);
            }
        }
    });

    JNI_LOGI("Launched BitPrism16 session with %s", soPath.c_str());
    return JNI_TRUE;
}

JNIEXPORT jstring JNICALL
Java_com_bitprism16_bridge_NativeEngine_nativeLastLaunchFirmwareError(JNIEnv* env, jobject /*thiz*/) {
    const auto text = g_engine.firmwareDiagnostic.message();
    return env->NewStringUTF(text.c_str());
}

JNIEXPORT void JNICALL
Java_com_bitprism16_bridge_NativeEngine_nativeStopSession(JNIEnv* /*env*/, jobject /*thiz*/) {
    stopSessionLocked();
}

JNIEXPORT void JNICALL
Java_com_bitprism16_bridge_NativeEngine_nativeResetSession(JNIEnv* /*env*/, jobject /*thiz*/) {
    std::lock_guard<std::mutex> lock(g_engine.runtimeMutex);
    if (auto* rt = g_engine.router.getRuntime()) {
        // Reset remains synchronous; do not reorder earlier preferences behind it.
        applyQueuedOptions(*rt, g_engine.runtimeOptions.epoch());
        g_engine.secondary.invalidate(g_engine.secondary.route().enabled);
        rt->reset();
    }
}

JNIEXPORT void JNICALL
Java_com_bitprism16_bridge_NativeEngine_nativeUpdateInput(
        JNIEnv* /*env*/, jobject /*thiz*/, jint buttons, jshort stickX, jshort stickY) {
    g_engine.buttons.store(static_cast<uint32_t>(buttons), std::memory_order_relaxed);
    g_engine.stickX.store(static_cast<int16_t>(stickX), std::memory_order_relaxed);
    g_engine.stickY.store(static_cast<int16_t>(stickY), std::memory_order_relaxed);
}

JNIEXPORT void JNICALL
Java_com_bitprism16_bridge_NativeEngine_nativeSetOption(JNIEnv* env, jobject /*thiz*/, jstring key, jstring value) {
    const auto epoch = g_engine.runtimeOptions.epoch();
    const std::string k = jstringToStd(env, key);
    const std::string v = jstringToStd(env, value);
    auto& st = g_engine.compositor.settings();
    if (!epoch && st.handheldSession.load(std::memory_order_relaxed)) {
        applyHostOption(k,v);
        // Queue handheld options on the next emulation frame, not UI lock.
        if (k == "dual_screen_active") g_engine.secondary.setEnabled(v == "1" || v == "true");
        else if(k=="widescreen_mode") g_engine.handheldWideMode.store(v=="extended"?1:v=="4_3"?2:0,std::memory_order_relaxed);
        return;
    }
    if (bitprism::RuntimeOptionQueue::isDeferred(k)) {
        // Never wait behind a potentially expensive Vulkan pass on the UI.
        // Epoch validation prevents an old request being applied in a new game.
        g_engine.runtimeOptions.enqueue(epoch,k,v);
        return;
    }
    // Preserve the established synchronous behavior for edge actions and
    // unrecognized options, including the ordering of earlier preferences.
    std::lock_guard<std::mutex> lock(g_engine.runtimeMutex);
    if (epoch && epoch == g_engine.runtimeOptions.epoch()) {
        if (auto* rt = g_engine.router.getRuntime()) {
            applyQueuedOptions(*rt, epoch);
            applyHostOption(k,v);
            rt->setOption(k.c_str(), v.c_str());
        }
    }
}

// Actual handheld core geometry after its most recent native frame.
JNIEXPORT jint JNICALL
Java_com_bitprism16_bridge_NativeEngine_nativeGetPrimarySize(JNIEnv*, jobject) {
    return static_cast<jint>(g_engine.handheldPrimarySize.load(std::memory_order_acquire));
}

JNIEXPORT jintArray JNICALL
Java_com_bitprism16_bridge_NativeEngine_nativeCopySecondaryFrame(JNIEnv* env, jobject, jlong lastGeneration) {
    bitprism::SecondaryMailbox::Snapshot snapshot{};
    if (!g_engine.secondary.trySnapshot(lastGeneration,snapshot)) return nullptr;
    // Holding shared ownership makes any concurrently replaced/unloaded frame
    // safe, while allocation and pixel transfer do not hold any mutex.
    const auto* img=snapshot.image.get();
    const jsize n=img?static_cast<jsize>(img->argb.size()):0;
    jintArray result=env->NewIntArray(n+3);
    if(!result) return nullptr;
    const jint header[]={static_cast<jint>(snapshot.token),img?static_cast<jint>(img->width):0,img?static_cast<jint>(img->height):0};
    env->SetIntArrayRegion(result,0,3,header);
    if(n) env->SetIntArrayRegion(result,3,n,reinterpret_cast<const jint*>(img->argb.data()));
    return result;
}

JNIEXPORT jbyteArray JNICALL
Java_com_bitprism16_bridge_NativeEngine_nativeReadMemory(
        JNIEnv* env, jobject /*thiz*/, jint domain, jint address, jint size) {
    if (size <= 0 || size > 65536) return nullptr;
    std::vector<uint8_t> buf(static_cast<size_t>(size));
    size_t readN = 0;
    {
        std::lock_guard<std::mutex> lock(g_engine.runtimeMutex);
        if (auto* rt = g_engine.router.getRuntime()) {
            readN = rt->readMemory(static_cast<bitprism::MemoryDomain>(domain),
                                   static_cast<uint32_t>(address), buf.data(), buf.size());
        }
    }
    if (readN == 0) return nullptr;
    jbyteArray arr = env->NewByteArray(static_cast<jsize>(readN));
    env->SetByteArrayRegion(arr, 0, static_cast<jsize>(readN), reinterpret_cast<const jbyte*>(buf.data()));
    return arr;
}

JNIEXPORT jboolean JNICALL
Java_com_bitprism16_bridge_NativeEngine_nativeWriteMemory(
        JNIEnv* env, jobject /*thiz*/, jint domain, jint address, jbyteArray data) {
    if (!data) return JNI_FALSE;
    const jsize len = env->GetArrayLength(data);
    if (len <= 0 || len > 1024) return JNI_FALSE;
    std::vector<uint8_t> buf(static_cast<size_t>(len));
    env->GetByteArrayRegion(data, 0, len, reinterpret_cast<jbyte*>(buf.data()));

    std::lock_guard<std::mutex> lock(g_engine.runtimeMutex);
    if (auto* rt = g_engine.router.getRuntime()) {
        const size_t written = rt->writeMemory(static_cast<bitprism::MemoryDomain>(domain),
                                               static_cast<uint32_t>(address), buf.data(), buf.size());
        return (written == buf.size()) ? JNI_TRUE : JNI_FALSE;
    }
    return JNI_FALSE;
}

JNIEXPORT jstring JNICALL
Java_com_bitprism16_bridge_NativeEngine_nativeGetDriverLabel(JNIEnv* env, jobject /*thiz*/) {
    const std::string label = g_engine.compositor.activeDriverAndGpuLabel();
    return env->NewStringUTF(label.c_str());
}

JNIEXPORT jstring JNICALL
Java_com_bitprism16_bridge_NativeEngine_nativeGetActiveRuntimeName(JNIEnv* env, jobject /*thiz*/) {
    std::lock_guard<std::mutex> lock(g_engine.runtimeMutex);
    if (auto* rt = g_engine.router.getRuntime()) {
        const auto info = rt->getInfo();
        std::string label = info.name ? info.name : "Unknown Core";
        return env->NewStringUTF(label.c_str());
    }
    return env->NewStringUTF("Inactive");
}

JNIEXPORT jbyteArray JNICALL
Java_com_bitprism16_bridge_NativeEngine_nativeExportSaveData(JNIEnv* env, jobject /*thiz*/) {
    std::vector<uint8_t> buf;
    {
        std::lock_guard<std::mutex> lock(g_engine.runtimeMutex);
        auto* rt = g_engine.router.getRuntime();
        if (!rt) return nullptr;
        const size_t sz = rt->getSaveDataSize();
        if (sz == 0 || sz > 262144u) return nullptr;
        buf.resize(sz);
        if (!rt->exportSaveData(buf.data(), buf.size())) return nullptr;
    }
    jbyteArray arr = env->NewByteArray(static_cast<jsize>(buf.size()));
    env->SetByteArrayRegion(arr, 0, static_cast<jsize>(buf.size()), reinterpret_cast<const jbyte*>(buf.data()));
    return arr;
}

JNIEXPORT jboolean JNICALL
Java_com_bitprism16_bridge_NativeEngine_nativeImportSaveData(JNIEnv* env, jobject /*thiz*/, jbyteArray data) {
    if (!data) return JNI_FALSE;
    const jsize len = env->GetArrayLength(data);
    if (len <= 0 || len > 262144) return JNI_FALSE;
    std::vector<uint8_t> buf(static_cast<size_t>(len));
    env->GetByteArrayRegion(data, 0, len, reinterpret_cast<jbyte*>(buf.data()));
    std::lock_guard<std::mutex> lock(g_engine.runtimeMutex);
    if (auto* rt = g_engine.router.getRuntime()) {
        return rt->importSaveData(buf.data(), buf.size()) ? JNI_TRUE : JNI_FALSE;
    }
    return JNI_FALSE;
}

} // extern "C"
