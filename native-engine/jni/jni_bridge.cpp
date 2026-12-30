#include "audio/prism_audio.h"
#include "bitprism_runtime.h"
#include "render/prism_vulkan.h"
#include "router/runtime_router.h"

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
    if (eng && eng->surfaceAttached.load(std::memory_order_relaxed)) {
        eng->compositor.renderLayeredFrame(scene);
    }
}

void onAudioBridge(const int16_t* pcm, size_t frames, uint32_t sampleRate, void* userData) {
    auto* eng = static_cast<EngineState*>(userData);
    if (eng) {
        eng->audio.pushSamples(pcm, frames, sampleRate);
    }
}

void onLogBridge(int level, const char* msg, void* /*userData*/) {
    __android_log_print(level >= 2 ? ANDROID_LOG_ERROR : ANDROID_LOG_INFO, "BitPrismCore", "%s", msg ? msg : "");
}

std::string jstringToStd(JNIEnv* env, jstring s) {
    if (!s) return {};
    const char* raw = env->GetStringUTFChars(s, nullptr);
    std::string out(raw ? raw : "");
    if (raw) env->ReleaseStringUTFChars(s, raw);
    return out;
}

void stopSessionLocked() {
    g_engine.running.store(false, std::memory_order_release);
    if (g_engine.gameThread.joinable()) {
        g_engine.gameThread.join();
    }
    g_engine.audio.stop();
    std::lock_guard<std::mutex> lock(g_engine.runtimeMutex);
    g_engine.router.unload();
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
    }

    g_engine.compositor.settings().dualScreenActive.store(dualScreenActive == JNI_TRUE, std::memory_order_relaxed);
    g_engine.audio.start();
    g_engine.running.store(true, std::memory_order_release);

    g_engine.gameThread = std::thread([]() {
        using clock = std::chrono::steady_clock;
        constexpr auto kFrameDur = std::chrono::microseconds(16667);
        while (g_engine.running.load(std::memory_order_acquire)) {
            const auto t0 = clock::now();
            bitprism::InputState inp{};
            inp.buttons    = g_engine.buttons.load(std::memory_order_relaxed);
            inp.leftStickX = g_engine.stickX.load(std::memory_order_relaxed);
            inp.leftStickY = g_engine.stickY.load(std::memory_order_relaxed);

            {
                std::lock_guard<std::mutex> lock(g_engine.runtimeMutex);
                if (auto* rt = g_engine.router.getRuntime()) {
                    rt->runFrame(inp);
                }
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

JNIEXPORT void JNICALL
Java_com_bitprism16_bridge_NativeEngine_nativeStopSession(JNIEnv* /*env*/, jobject /*thiz*/) {
    stopSessionLocked();
}

JNIEXPORT void JNICALL
Java_com_bitprism16_bridge_NativeEngine_nativeResetSession(JNIEnv* /*env*/, jobject /*thiz*/) {
    std::lock_guard<std::mutex> lock(g_engine.runtimeMutex);
    if (auto* rt = g_engine.router.getRuntime()) {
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
    const std::string k = jstringToStd(env, key);
    const std::string v = jstringToStd(env, value);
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

    std::lock_guard<std::mutex> lock(g_engine.runtimeMutex);
    if (auto* rt = g_engine.router.getRuntime()) {
        rt->setOption(k.c_str(), v.c_str());
    }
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
