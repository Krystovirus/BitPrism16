// SPDX-License-Identifier: GPL-3.0-only
// Synthetic inert disk header and deliberately invalid local file; no actual firmware or game.
#include "router/runtime_router.h"
#include "jni/firmware_launch_diagnostics.h"
#include <cassert>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <vector>
using namespace bitprism;
int main(int argc, char** argv) {
    if (argc != 2) return 2;
    namespace fs = std::filesystem;
    auto dir = fs::temp_directory_path() / ("bp-fds-smoke-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    assert(fs::create_directory(dir));
    const auto path = dir.string();
    std::vector<uint8_t> disk(16+65500, 0); disk[0]='F'; disk[1]='D'; disk[2]='S'; disk[3]=0x1a; disk[4]=1;
    FirmwareLaunchDiagnostics diagnostic;
    RuntimeRouter router;
    assert(router.loadPlugin(argv[1]));
    RuntimeConfig config{}; config.saveDir = path.c_str();
    HostCallbacks calls{}; calls.userData = &diagnostic;
    calls.onLog = [](int, const char* text, void* context) { if(text) static_cast<FirmwareLaunchDiagnostics*>(context)->record(text); };
    auto* runtime = router.getRuntime(); assert(runtime->init(config,calls));
    {
        FirmwareLaunchDiagnostics::Capture capture(diagnostic);
        assert(!runtime->loadGame(disk.data(),disk.size(),"synthetic.fds"));
        assert(diagnostic.message().find("FDS BIOS ROM image missing!") != std::string::npos || diagnostic.message().find("FDS BIOS image (disksys.rom) missing") != std::string::npos);
    }
    // Deliberately malformed one-byte local input; no copyrighted firmware payload.
    { std::ofstream invalid(dir/"disksys.rom",std::ios::binary); invalid.put('x'); assert(invalid.good()); }
    {
        FirmwareLaunchDiagnostics::Capture capture(diagnostic);
        assert(!runtime->loadGame(disk.data(),disk.size(),"synthetic.fds"));
        assert(diagnostic.message().find("Error reading FDS BIOS ROM image.") != std::string::npos || diagnostic.message().find("Error reading FDS BIOS image (disksys.rom)") != std::string::npos);
    }
    router.unload();
    fs::remove_all(dir);
    std::cout << "FCEUmm FDS missing and invalid BIOS refusal + host diagnostic transport PASS\n";
}
