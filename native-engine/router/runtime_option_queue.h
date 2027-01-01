#pragma once
#include <algorithm>
#include <cstdint>
#include <mutex>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace bitprism {
// Only idempotent preference setters are deferred. Edge actions (save/load,
// disk flip, reset, and unrecognized plugin options) remain synchronous.
class RuntimeOptionQueue {
public:
    using Epoch = uint64_t;
    struct Option { std::string key, value; };
    static bool isDeferred(std::string_view key) {
        return key == "preset" || key == "pbr_normals" || key == "radiance_gi" ||
               key == "water_ssr" || key == "graphics_style" ||
               key == "widescreen_mode" || key == "widescreen" ||
               key == "dual_screen_active" || key == "nes_region" ||
               key == "audio_muted";
    }
    Epoch open() {
        std::lock_guard lock(m_mutex);
        m_pending.clear(); m_active=true;
        return ++m_epoch;
    }
    void close() {
        std::lock_guard lock(m_mutex);
        m_pending.clear(); m_active=false; ++m_epoch;
    }
    Epoch epoch() const {
        std::lock_guard lock(m_mutex);
        return m_active ? m_epoch : 0;
    }
    bool enqueue(Epoch epoch, std::string key, std::string value) {
        if (!isDeferred(key)) return false;
        std::lock_guard lock(m_mutex);
        if (!m_active || epoch != m_epoch) return false;
        // Last value wins for identical preference keys, but keep the ordering
        // of the latest writes to distinct keys (including widescreen aliases).
        // Bounded by the explicit allowlist, even during a very slow GPU frame.
        auto old=std::find_if(m_pending.begin(),m_pending.end(),
            [&key](const Option& o){return o.key==key;});
        if(old!=m_pending.end()) m_pending.erase(old);
        m_pending.push_back({std::move(key),std::move(value)});
        return true;
    }
    std::vector<Option> take(Epoch epoch) {
        std::vector<Option> result;
        std::lock_guard lock(m_mutex);
        if(m_active && epoch==m_epoch) result.swap(m_pending);
        return result;
    }
private:
    mutable std::mutex m_mutex;
    bool m_active=false;
    Epoch m_epoch=0;
    std::vector<Option> m_pending;
};
} // namespace bitprism
