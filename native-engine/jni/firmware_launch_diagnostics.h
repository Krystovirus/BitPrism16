#pragma once
#include <mutex>
#include <string>
#include <string_view>

namespace bitprism {
// Capture explicitly defined core messages during launch only, including WARN-level FCEUmm messages.
// This has a separate mutex because the synchronous callback runs inside the existing runtime lock.
class FirmwareLaunchDiagnostics {
    mutable std::mutex mutex_;
    bool active_ = false;
    std::string message_;
public:
    void begin() { std::lock_guard lock(mutex_); message_.clear(); active_ = true; }
    void end() { std::lock_guard lock(mutex_); active_ = false; }
    void record(std::string_view input) {
        std::lock_guard lock(mutex_);
        if (!active_) return;
        if (input.size() > 256) return;
        if (input.find("Missing or invalid local SNES firmware:") == std::string_view::npos &&
            input.find("Super Game Boy requires a local Game Boy companion cartridge") == std::string_view::npos &&
            input.find("Mapper 562 requires a local firmware/tgd-window.bin") == std::string_view::npos &&
            input.find("FDS BIOS ROM image missing!") == std::string_view::npos &&
            input.find("Error reading FDS BIOS ROM image.") == std::string_view::npos &&
            input.find("FDS BIOS image (disksys.rom) missing") == std::string_view::npos &&
            input.find("Error reading FDS BIOS image (disksys.rom)") == std::string_view::npos) return;
        // JNI receives only ASCII. Android will map these to fixed, known slot names, not display raw logs.
        for (char c : input) if ((c < 32 && c != '\n' && c != '\r') || c > 126) return;
        if (message_.find(input) == std::string::npos && message_.size() + input.size() + 1 <= 1024) {
            message_.append(input);
            message_.push_back('\n');
        }
    }
    std::string message() const { std::lock_guard lock(mutex_); return message_; }
    class Capture {
        FirmwareLaunchDiagnostics& d_;
    public:
        explicit Capture(FirmwareLaunchDiagnostics& d): d_(d) { d_.begin(); }
        ~Capture() { d_.end(); }
        Capture(const Capture&) = delete;
        Capture& operator=(const Capture&) = delete;
    };
};
}
