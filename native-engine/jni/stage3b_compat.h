#pragma once
#include <string>
#include <string_view>

namespace bitprism {
// Only retry a stock adapter when the primary core reports a specific missing
// chip it used to emulate. No ROM-supplied path, generic error or FDS fallback.
inline std::string stage3bCompatibilityPath(std::string_view primary, std::string_view message) {
    const auto slash = primary.rfind('/');
    if (slash == std::string_view::npos || primary.front() != '/') return {};
    const auto name = primary.substr(slash + 1);
    auto sibling = [&](const char* file) { return std::string(primary.substr(0, slash + 1)) + file; };
    if (name == "libfceumm_prism_plugin.so" &&
        message.find("Mapper 562 requires a local firmware/tgd-window.bin (32 or 2048 bytes).") != std::string_view::npos)
        return sibling("libfceumm_prism_stage3b.so");
    if (name != "libbsnes_hd_plugin.so") return {};
    constexpr std::string_view prefix = "Missing or invalid local SNES firmware: ";
    if (message.substr(0, prefix.size()) != prefix) return {};
    message.remove_prefix(prefix.size());
    for (std::string_view slot : {"dsp1.rom (8192 bytes).", "dsp1b.rom (8192 bytes).",
                                  "st010.rom (53248 bytes).", "cx4.rom (3072 bytes)."}) {
        if (message.substr(0, slot.size()) == slot) return sibling("libbsnes_hd_stage3b.so");
    }
    return {};
}
} // namespace bitprism
