#include "../jni/stage3b_compat.h"
#include "../jni/firmware_launch_diagnostics.h"
#include <cassert>
#include <cstdio>
int main() {
    using namespace bitprism;
    constexpr auto nes = "/lib/libfceumm_prism_plugin.so";
    constexpr auto snes = "/lib/libbsnes_hd_plugin.so";
    FirmwareLaunchDiagnostics d;
    FirmwareLaunchDiagnostics::Capture capture(d);
    d.record("Mapper 562 requires a local firmware/tgd-window.bin (32 or 2048 bytes).\n");
    assert(stage3bCompatibilityPath(nes, d.message()) == "/lib/libfceumm_prism_stage3b.so");
    assert(stage3bCompatibilityPath(snes, d.message()).empty());
    for (auto slot : {"dsp1.rom (8192 bytes).","dsp1b.rom (8192 bytes).",
                      "st010.rom (53248 bytes).","cx4.rom (3072 bytes)."}) {
        d.begin();
        d.record(std::string("Missing or invalid local SNES firmware: ") + slot + " Import it in Settings.");
        assert(stage3bCompatibilityPath(snes, d.message()) == "/lib/libbsnes_hd_stage3b.so");
        assert(stage3bCompatibilityPath(nes, d.message()).empty());
        assert(stage3bCompatibilityPath("/lib/libgbaduo_plugin.so", d.message()).empty());
        assert(stage3bCompatibilityPath("/lib/libbsnes_hd_stage3b.so", d.message()).empty());
        assert(stage3bCompatibilityPath("libbsnes_hd_plugin.so", d.message()).empty());
    }
    for (auto error : {"", "FDS BIOS ROM image missing!", "Super Game Boy requires a local Game Boy companion cartridge",
                       "Missing or invalid local SNES firmware: dsp3.rom (8192 bytes).",
                       "Missing or invalid local SNES firmware: dsp1.rom.bak (8192 bytes).",
                       "Missing or invalid local SNES firmware: st011.rom (53248 bytes).",
                       "Missing or invalid local SNES firmware: st018.rom (163840 bytes)."}) {
        assert(stage3bCompatibilityPath(nes, error).empty());
        assert(stage3bCompatibilityPath(snes, error).empty());
    }
    puts("PASS Stage 3B fallback routing, diagnostics, isolation and no recursion");
}
