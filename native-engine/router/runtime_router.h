#pragma once

#include "bitprism_runtime.h"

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
    bool isLoaded() const { return m_runtime != nullptr; }
    const std::string& lastError() const { return m_lastError; }

private:
    void* m_handle = nullptr;
    IRuntime* m_runtime = nullptr;
    DestroyRuntimeFn m_destroyFn = nullptr;
    std::string m_lastError;
};

} // namespace bitprism
