#include "bitprism_runtime.h"
#include "cores/ppu_tap/mesen_ppu_tap.h"
#include "cores/ppu_tap/prism_ppu_tap.h"
#include "router/runtime_router.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

using namespace bitprism;

struct CaptureStats {
    uint32_t frameCalls = 0;
    uint32_t audioCalls = 0;
    bool sawWorldLow    = false;
    bool sawSprites     = false;
    bool sawCanopyHigh  = false;
    bool sawColorMath   = false;
    bool sawHud         = false;
    bool zOrderValid    = true;
};

static void onLayeredFrame(const LayeredVideoFrame& scene, void* userData) {
    auto* st = static_cast<CaptureStats*>(userData);
    ++st->frameCalls;

    int16_t prevZ = -32768;
    for (uint32_t i = 0; i < scene.layerCount; ++i) {
        const auto& l = scene.layers[i];
        if (!l.colorBuffer.data || l.colorBuffer.pitch == 0) {
            std::fprintf(stderr, "FAIL: Layer %u has null data or zero pitch\n", i);
            std::exit(1);
        }
        if (l.zOrder < prevZ) st->zOrderValid = false;
        prevZ = l.zOrder;

        if (l.kind == LayerKind::BackgroundMain) st->sawWorldLow = true;
        if (l.kind == LayerKind::Sprites)        st->sawSprites = true;
        if (l.kind == LayerKind::Foreground)     st->sawCanopyHigh = true;
        if (l.kind == LayerKind::Effect)         st->sawColorMath = true;
        if (l.kind == LayerKind::Hud)            st->sawHud = true;
    }
}

static void onAudioSamples(const int16_t* pcm, size_t frames, uint32_t rate, void* userData) {
    auto* st = static_cast<CaptureStats*>(userData);
    if (pcm && frames > 0 && rate == 32040) {
        ++st->audioCalls;
    }
}

static bool testZPriorityRouting() {
    using namespace bitprism::ppu;
    // Verify Bug #1 fix: SNES BG1 prio=1 (tree canopy) MUST resolve ABOVE OBJ prio=2 (player)!
    const auto bWorld  = resolveSnesMode1Band(0, 0, true, false);
    const auto bSprite = resolveSnesMode1Band(4, 2, true, false);
    const auto bCanopy = resolveSnesMode1Band(0, 1, true, false);
    const auto bMath   = resolveSnesMode1Band(1, 0, true, true);
    const auto bHud    = resolveSnesMode1Band(2, 1, true, false);

    if (bWorld != PrismBand::WorldLow || bSprite != PrismBand::MainSprites ||
        bCanopy != PrismBand::CanopyHigh || bMath != PrismBand::ColorMathSubscreen ||
        bHud != PrismBand::HudOverlay) {
        std::fprintf(stderr, "FAIL: SNES Mode 1 Z-priority band resolution mismatch!\n");
        return false;
    }

    // Verify NES OAM behind-BG bit and HUD split
    MesenPpuTap nesTap;
    nesTap.hudTopEndY = 56;
    nesTap.allocate();
    nesTap.beginFrame(256, 240);
    nesTap.writeSpritePixel(10, 80, 0xFFFFFFFFu, true);  // behind BG -> BackdropFar
    nesTap.writeSpritePixel(10, 80, 0xFF00FF00u, false); // front -> MainSprites
    nesTap.writeBgPixel(10, 20, 0xFFFF0000u);            // y < 56 -> HudOverlay

    if (!nesTap.baseTap.bands[static_cast<size_t>(PrismBand::BackdropFar)].active ||
        !nesTap.baseTap.bands[static_cast<size_t>(PrismBand::MainSprites)].active ||
        !nesTap.baseTap.bands[static_cast<size_t>(PrismBand::HudOverlay)].active) {
        std::fprintf(stderr, "FAIL: NES MesenPpuTap Z-band split failed!\n");
        return false;
    }
    return true;
}

int main(int argc, char** argv) {
    if (argc < 2) {
        std::fprintf(stderr, "Usage: host_smoke_test <path-to-test_prism_plugin.(dll|so)>\n");
        return 2;
    }

    if (!testZPriorityRouting()) return 1;

    RuntimeRouter router;
    if (!router.loadPlugin(argv[1])) {
        std::fprintf(stderr, "FAIL: loadPlugin failed: %s\n", router.lastError().c_str());
        return 1;
    }

    IRuntime* rt = router.getRuntime();
    CaptureStats stats{};

    RuntimeConfig cfg{};
    cfg.saveDir = "";
    cfg.hdPackDir = "";
    cfg.profileJson = "";
    cfg.targetAspectRatio = 16.0f / 9.0f;
    cfg.enableWidescreen = true;
    cfg.dualScreenActive = false;

    HostCallbacks cbs{};
    cbs.onLayeredFrame = &onLayeredFrame;
    cbs.onAudioSamples = &onAudioSamples;
    cbs.userData = &stats;

    if (!rt->init(cfg, cbs)) {
        std::fprintf(stderr, "FAIL: rt->init() returned false\n");
        return 1;
    }

    // 1. WRAM read/write roundtrip
    uint8_t origItem = 0;
    if (rt->readMemory(MemoryDomain::WRAM, 0x0202, &origItem, 1) != 1) {
        std::fprintf(stderr, "FAIL: WRAM readMemory failed\n");
        return 1;
    }
    const uint8_t testItem = 0x0B; // Lantern
    if (rt->writeMemory(MemoryDomain::WRAM, 0x0202, &testItem, 1) != 1) {
        std::fprintf(stderr, "FAIL: WRAM writeMemory failed\n");
        return 1;
    }
    uint8_t readBack = 0;
    rt->readMemory(MemoryDomain::WRAM, 0x0202, &readBack, 1);
    if (readBack != testItem) {
        std::fprintf(stderr, "FAIL: WRAM roundtrip mismatch (%u != %u)\n", readBack, testItem);
        return 1;
    }
    rt->writeMemory(MemoryDomain::WRAM, 0x0202, &origItem, 1);

    // 2. Unified SRAM save migration roundtrip
    const size_t saveSize = rt->getSaveDataSize();
    std::vector<uint8_t> sramIn(saveSize, 0x5Au);
    std::vector<uint8_t> sramOut(saveSize, 0x00u);
    sramIn[0] = 0x42u;
    sramIn[saveSize - 1] = 0x99u;
    if (!rt->importSaveData(sramIn.data(), sramIn.size()) ||
        !rt->exportSaveData(sramOut.data(), sramOut.size()) ||
        std::memcmp(sramIn.data(), sramOut.data(), saveSize) != 0) {
        std::fprintf(stderr, "FAIL: SRAM export/import migration roundtrip failed\n");
        return 1;
    }

    // 3. Load dummy buffer & run 5 frames
    const uint8_t dummyRom[4] = {0x42, 0x50, 0x31, 0x36};
    if (!rt->loadGame(dummyRom, sizeof(dummyRom), "demo.bp16")) {
        std::fprintf(stderr, "FAIL: loadGame failed\n");
        return 1;
    }

    InputState input{};
    input.buttons = BTN_RIGHT;
    for (int f = 0; f < 5; ++f) {
        rt->runFrame(input);
    }

    if (stats.frameCalls != 5 || stats.audioCalls != 5 ||
        !stats.sawWorldLow || !stats.sawSprites || !stats.sawCanopyHigh ||
        !stats.sawColorMath || !stats.sawHud || !stats.zOrderValid) {
        std::fprintf(stderr, "FAIL: Frame/layer capture verification failed (frames=%u audio=%u zValid=%d)\n",
                     stats.frameCalls, stats.audioCalls, stats.zOrderValid ? 1 : 0);
        return 1;
    }

    router.unload();
    std::printf("PASS: host_smoke_test (ABI v2 + Z-priority PpuTap + WRAM/SRAM + 5 layered frames + 32040Hz audio)\n");
    return 0;
}
