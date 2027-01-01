#pragma once
#include "bitprism_secondary_frame.h"
#include <cstdint>
#include <memory>
#include <mutex>
#include <vector>

namespace bitprism {
// Immutable snapshots. No UI operation ever waits for runtime execution, the
// Vulkan renderer, a pixel-copy under lock, or another UI reader.
class SecondaryMailbox {
public:
    struct Route { uint64_t epoch; bool enabled; };
    struct Image { uint32_t width=0, height=0; std::vector<uint32_t> argb; };
    struct Snapshot { uint32_t token=0; std::shared_ptr<const Image> image; };

    Route route() const {
        std::lock_guard lock(m_mutex);
        return {m_epoch,m_enabled};
    }
    void setEnabled(bool enabled) {
        std::lock_guard lock(m_mutex);
        if(m_enabled==enabled) return;
        invalidateLocked(enabled);
    }
    // Reset/start/unload supersede even a queued in-flight capture.
    void invalidate(bool enabled) {
        std::lock_guard lock(m_mutex);
        invalidateLocked(enabled);
    }
    void publish(Route route, const BpSecondaryFrameV1& frame) {
        // Expensive copy completely outside mutex; the plugin buffer is valid
        // during this call (the emulation thread owns its runtime lock).
        std::shared_ptr<Image> next;
        if(frame.argb && frame.width && frame.height && frame.width<=1024 && frame.height<=1024) {
            next=std::make_shared<Image>();
            next->width=frame.width; next->height=frame.height;
            next->argb.assign(frame.argb, frame.argb+size_t(frame.width)*frame.height);
        }
        std::lock_guard lock(m_mutex);
        if(!route.enabled || !m_enabled || route.epoch!=m_epoch) return;
        if(!next && !m_image) return;
        m_image=std::move(next); ++m_token;
    }
    bool trySnapshot(int64_t last,Snapshot& out) const {
        std::unique_lock lock(m_mutex,std::try_to_lock);
        if(!lock || (last>=0 && static_cast<uint32_t>(last)==m_token)) return false;
        out.token=m_token; out.image=m_image;
        return true;
    }
private:
    void invalidateLocked(bool enabled) {
        m_enabled=enabled; ++m_epoch; ++m_token; m_image.reset();
    }
    mutable std::mutex m_mutex;
    bool m_enabled=false;
    uint64_t m_epoch=1;
    uint32_t m_token=1;
    std::shared_ptr<const Image> m_image;
};
} // namespace bitprism
