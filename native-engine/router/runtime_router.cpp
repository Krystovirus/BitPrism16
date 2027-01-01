#include "runtime_router.h"

#include <cstdio>

#if defined(__ANDROID__)
#include <android/log.h>
#define BP_LOGI(...) __android_log_print(ANDROID_LOG_INFO,  "BitPrismRouter", __VA_ARGS__)
#define BP_LOGE(...) __android_log_print(ANDROID_LOG_ERROR, "BitPrismRouter", __VA_ARGS__)
#else
#define BP_LOGI(...) do { std::fprintf(stdout, "[BitPrismRouter] "); std::fprintf(stdout, __VA_ARGS__); std::fprintf(stdout, "\n"); } while (0)
#define BP_LOGE(...) do { std::fprintf(stderr, "[BitPrismRouter ERROR] "); std::fprintf(stderr, __VA_ARGS__); std::fprintf(stderr, "\n"); } while (0)
#endif

#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#else
#include <dlfcn.h>
#endif

namespace bitprism {

RuntimeRouter::~RuntimeRouter() {
    unload();
}

bool RuntimeRouter::loadPlugin(const std::string& pluginPath) {
    unload();
    m_lastError.clear();

#if defined(_WIN32)
    HMODULE mod = ::LoadLibraryA(pluginPath.c_str());
    if (!mod) {
        m_lastError = "LoadLibraryA failed for " + pluginPath;
        BP_LOGE("%s (err=%lu)", m_lastError.c_str(), static_cast<unsigned long>(::GetLastError()));
        return false;
    }
    m_handle = static_cast<void*>(mod);

    auto getAbiFn = reinterpret_cast<GetAbiVersionFn>(::GetProcAddress(mod, "bp_get_abi_version"));
    auto createFn = reinterpret_cast<CreateRuntimeFn>(::GetProcAddress(mod, "bp_create_runtime"));
    m_destroyFn   = reinterpret_cast<DestroyRuntimeFn>(::GetProcAddress(mod, "bp_destroy_runtime"));
#else
    m_handle = ::dlopen(pluginPath.c_str(), RTLD_NOW | RTLD_LOCAL);
    if (!m_handle) {
        const char* err = ::dlerror();
        m_lastError = std::string("dlopen failed: ") + (err ? err : "unknown");
        BP_LOGE("%s (%s)", m_lastError.c_str(), pluginPath.c_str());
        return false;
    }

    auto getAbiFn = reinterpret_cast<GetAbiVersionFn>(::dlsym(m_handle, "bp_get_abi_version"));
    auto createFn = reinterpret_cast<CreateRuntimeFn>(::dlsym(m_handle, "bp_create_runtime"));
    m_destroyFn   = reinterpret_cast<DestroyRuntimeFn>(::dlsym(m_handle, "bp_destroy_runtime"));
#endif

    if (!getAbiFn || !createFn || !m_destroyFn) {
        m_lastError = "Missing ABI v2 exported C symbols in " + pluginPath;
        BP_LOGE("%s", m_lastError.c_str());
        unload();
        return false;
    }

    const uint32_t pluginAbi = getAbiFn();
    if (pluginAbi != kRuntimeAbiVersion) {
        m_lastError = "ABI mismatch: expected " + std::to_string(kRuntimeAbiVersion) +
                      ", got " + std::to_string(pluginAbi);
        BP_LOGE("%s (%s)", m_lastError.c_str(), pluginPath.c_str());
        unload();
        return false;
    }

    m_runtime = createFn();
    if (!m_runtime) {
        m_lastError = "bp_create_runtime() returned nullptr for " + pluginPath;
        BP_LOGE("%s", m_lastError.c_str());
        unload();
        return false;
    }

    const RuntimeInfo info = m_runtime->getInfo();
    if (info.capabilities & CAP_SECONDARY_FRAME) {
#if defined(_WIN32)
        m_secondary = reinterpret_cast<GetSecondaryFrameFn>(::GetProcAddress(mod, "bp_get_secondary_frame_v1"));
#else
        m_secondary = reinterpret_cast<GetSecondaryFrameFn>(::dlsym(m_handle, "bp_get_secondary_frame_v1"));
#endif
    }
    BP_LOGI("Loaded plugin: %s v%s (id=%s, caps=0x%X)",
            info.name ? info.name : "?",
            info.version ? info.version : "?",
            info.id ? info.id : "?",
            info.capabilities);
    return true;
}

void RuntimeRouter::unload() {
    if (m_runtime) {
        m_runtime->shutdown();
        if (m_destroyFn) {
            m_destroyFn(m_runtime);
        }
        m_runtime = nullptr;
    }
    m_secondary = nullptr;
    m_destroyFn = nullptr;

    if (m_handle) {
#if defined(_WIN32)
        ::FreeLibrary(static_cast<HMODULE>(m_handle));
#else
        ::dlclose(m_handle);
#endif
        m_handle = nullptr;
    }
}

} // namespace bitprism
