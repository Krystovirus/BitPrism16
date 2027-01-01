#pragma once

#include "bitprism_secondary_frame.h"

#include <string>

namespace bitprism {

class RuntimeRouter {
public:
    RuntimeRouter() = default;
    ~RuntimeRouter();

    RuntimeRouter(const RuntimeRouter&) = delete;
    RuntimeRouter& operator=(const RuntimeRouter&) = delete;

    bool loadPlugin(const std::string& pluginPath);
    void unload();

    IRuntime* getRuntime() const { return m_runtime; }
    bool secondaryFrame(BpSecondaryFrameV1& out) const {
        return m_runtime && m_secondary && m_secondary(m_runtime, &out);
    }
    bool isLoaded() const { return m_runtime != nullptr; }
    const std::string& lastError() const { return m_lastError; }

private:
    void* m_handle = nullptr;
    IRuntime* m_runtime = nullptr;
    GetSecondaryFrameFn m_secondary = nullptr;
    DestroyRuntimeFn m_destroyFn = nullptr;
    std::string m_lastError;
};

} // namespace bitprism
