#include "../native-engine/jni/firmware_launch_diagnostics.h"
#include <cassert>
#include <iostream>
int main() {
    bitprism::FirmwareLaunchDiagnostics d;
    const char* tgd = "Mapper 562 requires a local firmware/tgd-window.bin (32 or 2048 bytes).\n";
    d.record(tgd); assert(d.message().empty());
    {
        decltype(d)::Capture capture(d);
        d.record("unrelated firmware message from an arbitrary path"); assert(d.message().empty());
        d.record(tgd); d.record(tgd); d.record("Generic load failure");
        auto first = d.message(); assert(first == std::string(tgd) + '\n');
        d.record("Missing or invalid local SNES firmware: dsp2.rom (8192 bytes). Import it in Settings.");
        d.record("Super Game Boy requires a local Game Boy companion cartridge in Settings (sgb-cart.gb).");
        assert(d.message().find("dsp2.rom") != std::string::npos);
        assert(d.message().find("sgb-cart.gb") != std::string::npos);
        assert(d.message().find("tgd-window.bin") != std::string::npos);
        d.record("FDS BIOS ROM image missing!\n");
        d.record("Error reading FDS BIOS ROM image.\n");
        assert(d.message().find("FDS BIOS ROM image missing!") != std::string::npos);
        assert(d.message().find("Error reading FDS BIOS ROM image.") != std::string::npos);
        d.record("FDS BIOS image (disksys.rom) missing");
        d.record("Error reading FDS BIOS image (disksys.rom)");
        assert(d.message().find("FDS BIOS image (disksys.rom) missing") != std::string::npos);
        assert(d.message().find("Error reading FDS BIOS image (disksys.rom)") != std::string::npos);
        d.record(std::string("Missing or invalid local SNES firmware: ") + std::string(300,'x'));
        d.record("Missing or invalid local SNES firmware:\001");
        assert(d.message().find(std::string(50, 'x')) == std::string::npos); // oversized string not included
        assert(d.message().find('\001') == std::string::npos);
    }
    auto old = d.message(); d.record("Missing or invalid local SNES firmware: dsp4.rom"); assert(old == d.message());
    { decltype(d)::Capture next(d); assert(d.message().empty()); }
    std::cout << "Firmware launch diagnostics smoke PASS\n";
}
