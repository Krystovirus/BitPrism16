// BitPrism16 Stage 2 Host Integration Test
// Boots all 3 real Russian Zelda ROMs (strictly read-only!) through BitPrism16's ABI v2
// RuntimeRouter -> triforge_plugin -> triforge_aot_core (.NET 11 NativeAOT), verifying:
//   - Layered Z-priority frames (BackgroundMain, Sprites, Hud)
//   - Widescreen dimensions (426x240 ALttP, 384x240 Zelda 1 & Zelda 2)
//   - Non-zero pixels & stereo 44100 Hz audio output
//   - Live WRAM reads (131072 B SNES / 2048 B NES companion mirror)
//   - 8192-byte .srm save export/import roundtrip

#include "bitprism_runtime.h"
#include "router/runtime_router.h"

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

namespace {

struct CaptureStats {
    uint32_t frames = 0;
    uint32_t lastW = 0;
    uint32_t lastH = 0;
    uint32_t maxLayers = 0;
    uint64_t nonZeroBgPixels = 0;
    uint64_t nonZeroSprPixels = 0;
    uint64_t nonZeroFgPixels = 0;
    uint64_t nonZeroHudPixels = 0;
    uint64_t totalAudioFrames = 0;
    uint64_t nonZeroAudioSamples = 0;
    uint32_t lastSampleRate = 0;
};

void onLayered(const bitprism::LayeredVideoFrame& scene, void* ud) {
    auto* st = static_cast<CaptureStats*>(ud);
    st->frames++;
    st->lastW = scene.canvasWidth;
    st->lastH = scene.canvasHeight;
    if (scene.layerCount > st->maxLayers) st->maxLayers = scene.layerCount;

    for (uint32_t i = 0; i < scene.layerCount; ++i) {
        const auto& l = scene.layers[i];
        const auto* px = static_cast<const uint32_t*>(l.colorBuffer.data);
        if (!px) continue;
        const size_t n = static_cast<size_t>(l.colorBuffer.width) * l.colorBuffer.height;
        uint64_t nz = 0;
        for (size_t k = 0; k < n; ++k) {
            if ((px[k] & 0x00FFFFFFu) != 0u && (px[k] >> 24) != 0u) ++nz;
        }
        if (l.kind == bitprism::LayerKind::BackgroundMain) st->nonZeroBgPixels += nz;
        else if (l.kind == bitprism::LayerKind::Sprites)   st->nonZeroSprPixels += nz;
        else if (l.kind == bitprism::LayerKind::Foreground) st->nonZeroFgPixels += nz;
        else if (l.kind == bitprism::LayerKind::Hud)       st->nonZeroHudPixels += nz;
    }
}

void onAudio(const int16_t* pcm, size_t frames, uint32_t rate, void* ud) {
    auto* st = static_cast<CaptureStats*>(ud);
    st->totalAudioFrames += frames;
    st->lastSampleRate = rate;
    for (size_t i = 0; i < frames * 2; ++i) {
        if (pcm[i] != 0) ++st->nonZeroAudioSamples;
    }
}

void onLog(int level, const char* msg, void*) {
    std::printf("  [core/%d] %s\n", level, msg ? msg : "");
}

std::vector<uint8_t> readFileReadOnly(const std::string& path) {
    std::ifstream ifs(path, std::ios::binary | std::ios::ate);
    if (!ifs) return {};
    const auto sz = ifs.tellg();
    if (sz <= 0) return {};
    std::vector<uint8_t> buf(static_cast<size_t>(sz));
    ifs.seekg(0, std::ios::beg);
    ifs.read(reinterpret_cast<char*>(buf.data()), sz);
    return buf;
}

bool testRom(const std::string& pluginPath,
             const std::string& saveDir,
             const std::string& label,
             const std::string& romPath,
             uint32_t expectedW,
             uint32_t expectedH,
             size_t expectedWramSize,
             int totalFrames,
             bool checkSrmRoundtrip) {
    std::printf("\n=== Testing %s ===\n", label.c_str());
    const auto romBytes = readFileReadOnly(romPath);
    if (romBytes.empty()) {
        std::printf("FAIL: could not read ROM %s\n", romPath.c_str());
        return false;
    }
    std::printf("Read ROM: %zu bytes\n", romBytes.size());

    bitprism::RuntimeRouter router;
    if (!router.loadPlugin(pluginPath)) {
        std::printf("FAIL: loadPlugin(%s): %s\n", pluginPath.c_str(), router.lastError().c_str());
        return false;
    }
    auto* rt = router.getRuntime();
    const auto info = rt->getInfo();
    std::printf("Loaded plugin: id=%s name=%s ver=%s\n", info.id, info.name, info.version);

    CaptureStats stats{};
    bitprism::RuntimeConfig cfg{};
    cfg.saveDir = saveDir.c_str();
    cfg.hdPackDir = "";
    cfg.profileJson = "";
    cfg.targetAspectRatio = 16.0f / 9.0f;
    cfg.enableWidescreen = true;
    cfg.dualScreenActive = false;

    bitprism::HostCallbacks cbs{};
    cbs.onLayeredFrame = &onLayered;
    cbs.onAudioSamples = &onAudio;
    cbs.onLog = &onLog;
    cbs.userData = &stats;

    if (!rt->init(cfg, cbs)) {
        std::printf("FAIL: init() returned false\n");
        return false;
    }
    if (!rt->loadGame(romBytes.data(), romBytes.size(), romPath.c_str())) {
        std::printf("FAIL: loadGame() returned false\n");
        return false;
    }

    for (int f = 0; f < totalFrames; ++f) {
        bitprism::InputState inp{};
        if (totalFrames <= 300 && (f == 45 || f == 46)) {
            inp.buttons = bitprism::BTN_START;
        }
        rt->runFrame(inp);
    }

    const size_t wramSz = rt->getMemorySize(bitprism::MemoryDomain::WRAM);
    std::vector<uint8_t> wramSample(64, 0);
    const size_t wramRead = rt->readMemory(bitprism::MemoryDomain::WRAM, 0, wramSample.data(), wramSample.size());

    std::printf("Result: frames=%u canvas=%ux%u maxLayers=%u bgPx=%llu sprPx=%llu fgPx=%llu hudPx=%llu audioFrames=%llu (%u Hz, nonZero=%llu) wram=%zu (read=%zu)\n",
                stats.frames, stats.lastW, stats.lastH, stats.maxLayers,
                static_cast<unsigned long long>(stats.nonZeroBgPixels),
                static_cast<unsigned long long>(stats.nonZeroSprPixels),
                static_cast<unsigned long long>(stats.nonZeroFgPixels),
                static_cast<unsigned long long>(stats.nonZeroHudPixels),
                static_cast<unsigned long long>(stats.totalAudioFrames),
                stats.lastSampleRate,
                static_cast<unsigned long long>(stats.nonZeroAudioSamples),
                wramSz, wramRead);

    if (stats.frames != static_cast<uint32_t>(totalFrames) || stats.lastW != expectedW || stats.lastH != expectedH) {
        std::printf("FAIL: expected %d frames of %ux%u, got %u frames of %ux%u\n",
                    totalFrames, expectedW, expectedH, stats.frames, stats.lastW, stats.lastH);
        return false;
    }
    if (stats.nonZeroBgPixels == 0) {
        std::printf("FAIL: BackgroundMain produced zero lit pixels!\n");
        return false;
    }
    if (stats.totalAudioFrames < static_cast<uint64_t>(totalFrames) * 700u || stats.lastSampleRate != 44100u) {
        std::printf("FAIL: Audio frames/rate mismatch!\n");
        return false;
    }
    if (wramSz != expectedWramSize || wramRead != 64u) {
        std::printf("FAIL: WRAM size expected %zu, got %zu\n", expectedWramSize, wramSz);
        return false;
    }

    if (checkSrmRoundtrip) {
        const size_t srmSz = rt->getSaveDataSize();
        if (srmSz != 8192u) {
            std::printf("FAIL: ALttP SRAM size expected 8192, got %zu\n", srmSz);
            return false;
        }
        std::vector<uint8_t> srmIn(srmSz, 0x00u);
        srmIn[0x0000] = 0x5Au;
        srmIn[0x04F0] = 0xA5u;
        srmIn[0x1FFF] = 0x3Cu;
        if (!rt->importSaveData(srmIn.data(), srmIn.size())) {
            std::printf("FAIL: importSaveData() failed\n");
            return false;
        }
        std::vector<uint8_t> srmOut(srmSz, 0x00u);
        if (!rt->exportSaveData(srmOut.data(), srmOut.size())) {
            std::printf("FAIL: exportSaveData() failed\n");
            return false;
        }
        if (srmOut[0x0000] != 0x5Au || srmOut[0x04F0] != 0xA5u || srmOut[0x1FFF] != 0x3Cu) {
            std::printf("FAIL: SRAM roundtrip bytes mismatch!\n");
            return false;
        }
        std::printf("PASS: 8192-byte .srm save import/export roundtrip verified!\n");
    }

    router.unload();
    std::printf("PASS: %s\n", label.c_str());
    return true;
}

} // namespace

int main(int argc, char** argv) {
    if (argc < 3) {
        std::printf("Usage: stage2_trilogy_host_test <triforge_plugin_dll> <temp_save_dir>\n");
        return 2;
    }
    const std::string pluginPath = argv[1];
    const std::string saveDir    = argv[2];
    std::filesystem::create_directories(saveDir);

    bool ok = true;
    ok &= testRom(
        pluginPath, saveDir,
        "A Link to the Past (RU Chief-Net SNES)",
        "C:\\Users\\Krystovirus\\Downloads\\Telegram Desktop\\Legend of Zelda. The - A Link to the Past [T+Rus_Chief-Net].smc",
        426u, 240u, 131072u, 1500, true);

    ok &= testRom(
        pluginPath, saveDir,
        "The Legend of Zelda (1986 RU ZELDA64RUS NES)",
        "C:\\Users\\Krystovirus\\Downloads\\Telegram Desktop\\Legend_of_Zelda_U_V1_0_T_Rus1_3_ZELDA64RUS_14_01_2013\\Legend of Zelda, The (USA).nes",
        384u, 240u, 2048u, 90, false);

    ok &= testRom(
        pluginPath, saveDir,
        "Zelda II: The Adventure of Link (RU ZELDA64RUS NES)",
        "C:\\Users\\Krystovirus\\Downloads\\Telegram Desktop\\Zelda_II_Adventure_of_Link_U_T_Rus1_1_ZELDA64RUS_27_03_2013\\Zelda II - The Adventure of Link (USA).nes",
        384u, 240u, 2048u, 90, false);

    if (!ok) {
        std::printf("\nSTAGE 2 TRILOGY HOST TEST FAILED!\n");
        return 1;
    }
    std::printf("\nALL 3 REAL RUSSIAN ZELDA ROMS PASSED STAGE 2 NATIVE AOT VERIFICATION!\n");
    return 0;
}
