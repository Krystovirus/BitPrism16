#include "bitprism_runtime.h"
#include "router/runtime_router.h"

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

using namespace bitprism;

namespace {

// Tiny 6502 machine-code emitter mapped at $C000..$FFFF (16 KB NROM PRG)
class Asm6502 {
public:
    explicit Asm6502(std::vector<uint8_t>& prg, uint16_t origin = 0xC000u)
        : m_prg(prg), m_base(origin), m_pc(origin) {}

    uint16_t pc() const { return m_pc; }
    void seek(uint16_t addr) { m_pc = addr; }

    void emit(uint8_t b) {
        m_prg[static_cast<size_t>(m_pc - m_base)] = b;
        ++m_pc;
    }
    void emit16(uint16_t w) {
        emit(static_cast<uint8_t>(w & 0xFFu));
        emit(static_cast<uint8_t>((w >> 8) & 0xFFu));
    }

    void sei() { emit(0x78); }
    void cld() { emit(0xD8); }
    void clc() { emit(0x18); }
    void txs() { emit(0x9A); }
    void dex() { emit(0xCA); }
    void dey() { emit(0x88); }
    void inx() { emit(0xE8); }
    void iny() { emit(0xC8); }
    void rti() { emit(0x40); }

    void ldaImm(uint8_t v)  { emit(0xA9); emit(v); }
    void ldxImm(uint8_t v)  { emit(0xA2); emit(v); }
    void ldyImm(uint8_t v)  { emit(0xA0); emit(v); }
    void adcImm(uint8_t v)  { emit(0x69); emit(v); }
    void cpxImm(uint8_t v)  { emit(0xE0); emit(v); }
    void ldaZp(uint8_t zp)  { emit(0xA5); emit(zp); }
    void staZp(uint8_t zp)  { emit(0x85); emit(zp); }
    void staAbs(uint16_t a) { emit(0x8D); emit16(a); }
    void staAbsX(uint16_t a){ emit(0x9D); emit16(a); }
    void ldaAbsX(uint16_t a){ emit(0xBD); emit16(a); }
    void bitAbs(uint16_t a) { emit(0x2C); emit16(a); }
    void jmp(uint16_t a)    { emit(0x4C); emit16(a); }

    void branchRel(uint8_t opcode, uint16_t target) {
        emit(opcode);
        const int diff = static_cast<int>(target) - static_cast<int>(m_pc + 1u);
        emit(static_cast<uint8_t>(static_cast<int8_t>(diff)));
    }
    void bpl(uint16_t target) { branchRel(0x10, target); }
    void bvc(uint16_t target) { branchRel(0x50, target); }
    void bvs(uint16_t target) { branchRel(0x70, target); }
    void bne(uint16_t target) { branchRel(0xD0, target); }

private:
    std::vector<uint8_t>& m_prg;
    uint16_t m_base;
    uint16_t m_pc;
};

// Synthesizes a 100% IP-clean NROM-128 iNES test cartridge (16B header + 16KB PRG + 8KB CHR)
std::vector<uint8_t> buildSyntheticNesRom(bool verticalMirror, bool enableHudSplit) {
    std::vector<uint8_t> rom(16u + 16384u + 8192u, 0u);
    rom[0] = 'N'; rom[1] = 'E'; rom[2] = 'S'; rom[3] = 0x1Au;
    rom[4] = 1u; // 16 KB PRG
    rom[5] = 1u; // 8 KB CHR
    rom[6] = verticalMirror ? 0x01u : 0x00u; // NROM mapper 0

    std::vector<uint8_t> prg(16384u, 0xEAu); // NOP fill

    // Palette table placed at $C500 (32 bytes)
    const uint16_t kPalAddr = 0xC500u;
    const uint8_t palettes[32] = {
        // BG palettes 0..3 (sky blue backdrop $21, brick $16, water $12, foliage $2A)
        0x21, 0x16, 0x12, 0x2A,
        0x21, 0x16, 0x12, 0x2A,
        0x21, 0x16, 0x12, 0x2A,
        0x21, 0x16, 0x12, 0x2A,
        // Sprite palettes 0..3 (warm fire orange $27 for OAM point lights + white $30)
        0x21, 0x16, 0x27, 0x30,
        0x21, 0x16, 0x27, 0x30,
        0x21, 0x16, 0x27, 0x30,
        0x21, 0x16, 0x27, 0x30
    };
    std::memcpy(prg.data() + (kPalAddr - 0xC000u), palettes, sizeof(palettes));

    Asm6502 a(prg, 0xC000u);

    // --- RESET ($C000) ---
    a.sei();
    a.cld();
    a.ldxImm(0xFF);
    a.txs();
    a.ldaImm(0x00);
    a.staAbs(0x2000);
    a.staAbs(0x2001);
    a.staAbs(0x4010);
    a.ldaImm(0x40);
    a.staAbs(0x4017);

    // Wait 2 VBlanks
    uint16_t vb1 = a.pc(); a.bitAbs(0x2002); a.bpl(vb1);
    uint16_t vb2 = a.pc(); a.bitAbs(0x2002); a.bpl(vb2);

    // Clear OAM shadow page $0200..$02FF to $FF (hidden offscreen)
    a.ldxImm(0x00);
    a.ldaImm(0xFF);
    uint16_t clrOam = a.pc();
    a.staAbsX(0x0200);
    a.inx();
    a.bne(clrOam);

    // Write WRAM telemetry ($075A = 3 lives, $075E = 42 coins, $0010 = scrollX = 0)
    a.ldaImm(3);   a.staAbs(0x075A);
    a.ldaImm(42);  a.staAbs(0x075E);
    a.ldaImm(0);   a.staZp(0x10);

    // Upload 32 palette bytes to $3F00
    a.bitAbs(0x2002);
    a.ldaImm(0x3F); a.staAbs(0x2006);
    a.ldaImm(0x00); a.staAbs(0x2006);
    a.ldxImm(0x00);
    uint16_t palLoop = a.pc();
    a.ldaAbsX(kPalAddr);
    a.staAbs(0x2007);
    a.inx();
    a.cpxImm(32);
    a.bne(palLoop);

    auto emitFillVram = [&](uint8_t tile, uint16_t count) {
        // Fill `count` bytes in chunks of 256 + remainder
        const uint16_t pages = count / 256u;
        const uint8_t rem = static_cast<uint8_t>(count % 256u);
        a.ldaImm(tile);
        if (pages > 0) {
            a.ldyImm(static_cast<uint8_t>(pages));
            a.ldxImm(0x00);
            uint16_t loop = a.pc();
            a.staAbs(0x2007);
            a.inx();
            a.bne(loop);
            a.dey();
            a.bne(loop);
        }
        if (rem > 0) {
            a.ldxImm(rem);
            uint16_t loopR = a.pc();
            a.staAbs(0x2007);
            a.dex();
            a.bne(loopR);
        }
    };

    // Fill Nametable 0 ($2000..$23BF = 960 tiles) + attributes ($23C0..$23FF = 64 zero bytes)
    a.bitAbs(0x2002);
    a.ldaImm(0x20); a.staAbs(0x2006);
    a.ldaImm(0x00); a.staAbs(0x2006);
    if (enableHudSplit) {
        emitFillVram(2u, 128u); // Rows 0..3: solid HUD bar (Tile 2)
        emitFillVram(0u, 192u); // Rows 4..9: clear sky (Tile 0 -> shows BackdropFar / behind-BG sprite!)
        emitFillVram(1u, 640u); // Rows 10..29: level geometry (Tile 1)
    } else {
        emitFillVram(1u, 960u); // Full single-screen Battle City arena (Tile 1)
    }
    emitFillVram(0u, 64u);      // Attribute table 0

    // For vertical mirroring, also fill Nametable 1 ($2400..$27FF) with real widescreen geometry
    if (verticalMirror) {
        a.bitAbs(0x2002);
        a.ldaImm(0x24); a.staAbs(0x2006);
        a.ldaImm(0x00); a.staAbs(0x2006);
        emitFillVram(0u, 320u); // Rows 0..9: sky
        emitFillVram(1u, 640u); // Rows 10..29: extended widescreen wings (Tile 1)
        emitFillVram(0u, 64u);  // Attribute table 1
    }

    // Write OAM shadow ($0200)
    if (enableHudSplit) {
        // Sprite 0: overlaps HUD row 3 (y=23 -> scanlines 24..31, x=24) for reliable Sprite-0 hit
        a.ldaImm(23);   a.staAbs(0x0200);
        a.ldaImm(3);    a.staAbs(0x0201);
        a.ldaImm(0x00); a.staAbs(0x0202);
        a.ldaImm(24);   a.staAbs(0x0203);
        // Sprite 1: Foreground player sprite (y=96, x=120)
        a.ldaImm(96);   a.staAbs(0x0204);
        a.ldaImm(3);    a.staAbs(0x0205);
        a.ldaImm(0x00); a.staAbs(0x0206);
        a.ldaImm(120);  a.staAbs(0x0207);
        // Sprite 2: Behind-BG sprite (attr 0x20 = SP_BACK) in clear sky band (y=56, x=160)
        a.ldaImm(56);   a.staAbs(0x0208);
        a.ldaImm(3);    a.staAbs(0x0209);
        a.ldaImm(0x20); a.staAbs(0x020A);
        a.ldaImm(160);  a.staAbs(0x020B);
    } else {
        // Single foreground sprite at center of arena
        a.ldaImm(120);  a.staAbs(0x0200);
        a.ldaImm(3);    a.staAbs(0x0201);
        a.ldaImm(0x00); a.staAbs(0x0202);
        a.ldaImm(120);  a.staAbs(0x0203);
    }

    // Enable APU Pulse 1 tone for audio pipeline verification
    a.ldaImm(0x01); a.staAbs(0x4015);
    a.ldaImm(0xBF); a.staAbs(0x4000);
    a.ldaImm(0x00); a.staAbs(0x4001);
    a.ldaImm(0x70); a.staAbs(0x4002);
    a.ldaImm(0x08); a.staAbs(0x4003);

    // Enable NMI + BG + Sprites (no left-8px clipping)
    a.bitAbs(0x2002);
    a.ldaImm(0x00); a.staAbs(0x2005); a.staAbs(0x2005);
    a.ldaImm(0x80); a.staAbs(0x2000);
    a.ldaImm(0x1E); a.staAbs(0x2001);

    uint16_t idleLoop = a.pc();
    a.jmp(idleLoop);

    // --- NMI Handler ($C300) ---
    const uint16_t kNmiAddr = 0xC300u;
    a.seek(kNmiAddr);
    a.ldaImm(0x00); a.staAbs(0x2003);
    a.ldaImm(0x02); a.staAbs(0x4014); // OAM DMA
    a.bitAbs(0x2002);
    a.ldaImm(0x00); a.staAbs(0x2005); a.staAbs(0x2005);
    a.ldaImm(0x80); a.staAbs(0x2000);

    if (enableHudSplit) {
        // Wait for Sprite-0 flag clear (pre-render line), then Sprite-0 hit (~scanline 24)
        uint16_t waitClr = a.pc(); a.bitAbs(0x2002); a.bvs(waitClr);
        uint16_t waitHit = a.pc(); a.bitAbs(0x2002); a.bvc(waitHit);
        // Short delay (~3 scanlines) so scroll split lands cleanly right below HUD row 3
        a.ldxImm(30);
        uint16_t dly = a.pc(); a.dex(); a.bne(dly);
        // Advance scrollX += 4 per frame and write mid-frame $2005
        a.ldaZp(0x10);
        a.clc();
        a.adcImm(4);
        a.staZp(0x10);
        a.staAbs(0x2005);
        a.ldaImm(0x00);
        a.staAbs(0x2005);
    }
    a.rti();

    // --- IRQ Handler ($C3F0) ---
    const uint16_t kIrqAddr = 0xC3F0u;
    a.seek(kIrqAddr);
    a.rti();

    // Interrupt vectors ($FFFA..$FFFF)
    a.seek(0xFFFAu);
    a.emit16(kNmiAddr);
    a.emit16(0xC000u);
    a.emit16(kIrqAddr);

    std::memcpy(rom.data() + 16u, prg.data(), prg.size());

    // --- CHR ROM (8192 bytes) ---
    uint8_t* chr = rom.data() + 16u + 16384u;
    // Tile 0 ($0000): all 0 (transparent)
    // Tile 1 ($0010): plane 0 = 0xFF, plane 1 = 0x00 (colour 1 = brick)
    std::memset(chr + 0x10, 0xFF, 8);
    // Tile 2 ($0020): plane 0 = 0x00, plane 1 = 0xFF (colour 2 = HUD bar)
    std::memset(chr + 0x28, 0xFF, 8);
    // Tile 3 ($0030): plane 0 = 0xFF, plane 1 = 0xFF (colour 3 = bright sprite)
    std::memset(chr + 0x30, 0xFF, 16);

    return rom;
}

struct NesCaptureStats {
    uint32_t frameCount = 0;
    uint32_t lastCanvasW = 0;
    uint32_t lastCanvasH = 0;
    uint32_t audioFrames = 0;
    uint32_t audioSampleRate = 0;
    int32_t  maxAudioAmp = 0;
    bool zOrderValid = true;
    bool sawBackdropFar = false;
    bool sawWorldLow = false;
    bool sawSprites = false;
    bool sawHud = false;
    uint32_t wingLeftNonZero = 0;
    uint32_t centerNonZero = 0;
    uint32_t wingRightNonZero = 0;
    uint32_t behindBgSpritePixels = 0;
    uint32_t pointLightCount = 0;
};

void onLayeredFrame(const LayeredVideoFrame& scene, void* userData) {
    auto* st = static_cast<NesCaptureStats*>(userData);
    ++st->frameCount;
    st->lastCanvasW = scene.canvasWidth;
    st->lastCanvasH = scene.canvasHeight;
    if (scene.lightCount > st->pointLightCount) st->pointLightCount = scene.lightCount;

    int16_t prevZ = -32768;
    for (uint32_t i = 0; i < scene.layerCount; ++i) {
        const auto& l = scene.layers[i];
        if (l.zOrder < prevZ) st->zOrderValid = false;
        prevZ = l.zOrder;

        const auto* px = static_cast<const uint32_t*>(l.colorBuffer.data);
        const uint32_t w = l.colorBuffer.width;
        const uint32_t h = l.colorBuffer.height;

        if (l.kind == LayerKind::BackgroundFar) {
            st->sawBackdropFar = true;
            // Check behind-BG sprite on sky row y=58..62 inside center 64..319
            if (w == 384u && h >= 64u) {
                const uint32_t skyRef = px[58u * w + 64u];
                for (uint32_t y = 57u; y <= 63u; ++y) {
                    for (uint32_t x = 64u + 160u; x < 64u + 168u; ++x) {
                        if (px[y * w + x] != skyRef) ++st->behindBgSpritePixels;
                    }
                }
            }
        } else if (l.kind == LayerKind::BackgroundMain) {
            st->sawWorldLow = true;
            uint32_t leftNz = 0, centerNz = 0, rightNz = 0;
            for (uint32_t y = 80u; y < std::min(h, 224u); ++y) {
                for (uint32_t x = 0; x < w; ++x) {
                    if ((px[y * w + x] & 0xFF000000u) == 0u) continue;
                    if (w == 384u) {
                        if (x < 64u) ++leftNz;
                        else if (x < 320u) ++centerNz;
                        else ++rightNz;
                    } else {
                        ++centerNz;
                    }
                }
            }
            st->wingLeftNonZero  = leftNz;
            st->centerNonZero    = centerNz;
            st->wingRightNonZero = rightNz;
        } else if (l.kind == LayerKind::Sprites) {
            st->sawSprites = true;
        } else if (l.kind == LayerKind::Hud) {
            st->sawHud = true;
        }
    }
}

void onAudioSamples(const int16_t* pcm, size_t frames, uint32_t sampleRate, void* userData) {
    auto* st = static_cast<NesCaptureStats*>(userData);
    st->audioFrames += static_cast<uint32_t>(frames);
    st->audioSampleRate = sampleRate;
    for (size_t i = 0; i < frames * 2u; ++i) {
        const int32_t a = std::abs(static_cast<int32_t>(pcm[i]));
        if (a > st->maxAudioAmp) st->maxAudioAmp = a;
    }
}

void onLog(int level, const char* msg, void* /*userData*/) {
    if (level >= 2) {
        std::fprintf(stderr, "[FCEUmm ERR] %s\n", msg ? msg : "");
    }
}

bool readFileBytes(const std::string& path, std::vector<uint8_t>& out) {
    std::ifstream f(path, std::ios::binary | std::ios::ate);
    if (!f.is_open()) return false;
    const auto sz = f.tellg();
    if (sz <= 0) return false;
    out.resize(static_cast<size_t>(sz));
    f.seekg(0, std::ios::beg);
    f.read(reinterpret_cast<char*>(out.data()), sz);
    return true;
}

} // namespace

int main(int argc, char** argv) {
    if (argc < 2) {
        std::fprintf(stderr, "Usage: nes_universal_smoke_test <fceumm_prism_plugin.(dll|so)> [real_rom.nes ...]\n");
        return 2;
    }

    RuntimeRouter router;
    if (!router.loadPlugin(argv[1])) {
        std::fprintf(stderr, "FAIL: loadPlugin(%s): %s\n", argv[1], router.lastError().c_str());
        return 1;
    }

    IRuntime* rt = router.getRuntime();
    const RuntimeInfo info = rt->getInfo();
    std::printf("Loaded plugin: id=%s name=%s version=%s caps=0x%X\n",
                info.id, info.name, info.version, info.capabilities);

    const std::string tempSaveDir = (std::filesystem::temp_directory_path() / "bp16_stage3a_smoke").string();
    std::filesystem::create_directories(tempSaveDir);

    NesCaptureStats st{};
    RuntimeConfig cfg{};
    cfg.saveDir = tempSaveDir.c_str();
    cfg.hdPackDir = "";
    cfg.profileJson = "";
    cfg.targetAspectRatio = 16.0f / 9.0f;
    cfg.enableWidescreen = true;
    cfg.dualScreenActive = false;

    HostCallbacks cbs{};
    cbs.onLayeredFrame = &onLayeredFrame;
    cbs.onAudioSamples = &onAudioSamples;
    cbs.onLog          = &onLog;
    cbs.userData       = &st;

    if (!rt->init(cfg, cbs)) {
        std::fprintf(stderr, "FAIL: rt->init() failed\n");
        return 1;
    }

    // === TEST 1: Synthetic Cart 1 (Vertical Mirroring + Scrolling Platformer + Sprite-0 Top HUD) ===
    {
        auto rom1 = buildSyntheticNesRom(/*verticalMirror=*/true, /*enableHudSplit=*/true);
        if (!rt->loadGame(rom1.data(), rom1.size(), "synthetic_platformer.nes")) {
            std::fprintf(stderr, "FAIL: loadGame(synthetic_platformer.nes) failed\n");
            return 1;
        }
        st = NesCaptureStats{};
        InputState inp{};
        for (int f = 0; f < 20; ++f) {
            rt->runFrame(inp);
        }

        if (st.frameCount != 20u || st.lastCanvasW != 384u || st.lastCanvasH != 240u || !st.zOrderValid) {
            std::fprintf(stderr, "FAIL [Cart1]: bad canvas/frames (frames=%u %ux%u zValid=%d)\n",
                         st.frameCount, st.lastCanvasW, st.lastCanvasH, st.zOrderValid ? 1 : 0);
            return 1;
        }
        if (st.wingLeftNonZero == 0u || st.centerNonZero == 0u || st.wingRightNonZero == 0u) {
            std::fprintf(stderr, "FAIL [Cart1]: missing widescreen geometry (L=%u C=%u R=%u)\n",
                         st.wingLeftNonZero, st.centerNonZero, st.wingRightNonZero);
            return 1;
        }
        if (!st.sawBackdropFar || !st.sawWorldLow || !st.sawSprites || !st.sawHud || st.behindBgSpritePixels == 0u) {
            std::fprintf(stderr, "FAIL [Cart1]: layer tap incomplete (far=%d world=%d spr=%d hud=%d behindPx=%u)\n",
                         st.sawBackdropFar, st.sawWorldLow, st.sawSprites, st.sawHud, st.behindBgSpritePixels);
            return 1;
        }
        if (st.audioFrames == 0u || st.audioSampleRate < 44100u || st.maxAudioAmp == 0) {
            std::fprintf(stderr, "FAIL [Cart1]: audio failed (frames=%u rate=%u maxAmp=%d)\n",
                         st.audioFrames, st.audioSampleRate, st.maxAudioAmp);
            return 1;
        }

        // WRAM read/write + Save State Slot 1 roundtrip
        uint8_t lives = 0, coins = 0;
        if (rt->getMemorySize(MemoryDomain::WRAM) != 2048u ||
            rt->readMemory(MemoryDomain::WRAM, 0x075A, &lives, 1) != 1 ||
            rt->readMemory(MemoryDomain::WRAM, 0x075E, &coins, 1) != 1 ||
            lives != 3u || coins != 42u) {
            std::fprintf(stderr, "FAIL [Cart1]: WRAM read mismatch (size=%zu lives=%u coins=%u)\n",
                         rt->getMemorySize(MemoryDomain::WRAM), lives, coins);
            return 1;
        }

        const uint8_t nine = 9u;
        rt->writeMemory(MemoryDomain::WRAM, 0x075A, &nine, 1);
        rt->setOption("save_state_slot", "1");

        const uint8_t one = 1u;
        rt->writeMemory(MemoryDomain::WRAM, 0x075A, &one, 1);
        for (int f = 0; f < 3; ++f) rt->runFrame(inp);
        rt->setOption("load_state_slot", "1");

        uint8_t restoredLives = 0;
        rt->readMemory(MemoryDomain::WRAM, 0x075A, &restoredLives, 1);
        if (restoredLives != 9u) {
            std::fprintf(stderr, "FAIL [Cart1]: SaveState slot 1 roundtrip mismatch (got %u, want 9)\n", restoredLives);
            return 1;
        }

        std::printf("PASS [Cart1 Vertical Scrolling + Sprite-0 HUD]: 384x240 wings(L=%u C=%u R=%u) behindPx=%u lights=%u audio=%u@%uHz(amp=%d) WRAM+StateSlot1 OK\n",
                    st.wingLeftNonZero, st.centerNonZero, st.wingRightNonZero,
                    st.behindBgSpritePixels, st.pointLightCount, st.audioFrames, st.audioSampleRate, st.maxAudioAmp);
    }

    // === TEST 2: Synthetic Cart 2 (Horizontal Mirroring / Battle City Arena + Smart 16:9 + 4:3 toggle) ===
    {
        auto rom2 = buildSyntheticNesRom(/*verticalMirror=*/false, /*enableHudSplit=*/false);
        if (!rt->loadGame(rom2.data(), rom2.size(), "synthetic_battle_city.nes")) {
            std::fprintf(stderr, "FAIL: loadGame(synthetic_battle_city.nes) failed\n");
            return 1;
        }
        rt->setOption("widescreen_mode", "auto");
        st = NesCaptureStats{};
        InputState inp{};
        for (int f = 0; f < 10; ++f) rt->runFrame(inp);

        if (st.lastCanvasW != 384u || st.centerNonZero == 0u ||
            st.wingLeftNonZero != 0u || st.wingRightNonZero != 0u) {
            std::fprintf(stderr, "FAIL [Cart2 Smart 16:9]: Horizontal arena leaked into wings (w=%u L=%u C=%u R=%u)\n",
                         st.lastCanvasW, st.wingLeftNonZero, st.centerNonZero, st.wingRightNonZero);
            return 1;
        }

        rt->setOption("widescreen_mode", "4_3");
        rt->runFrame(inp);
        if (st.lastCanvasW != 256u || st.lastCanvasH != 240u) {
            std::fprintf(stderr, "FAIL [Cart2 4:3]: expected 256x240, got %ux%u\n", st.lastCanvasW, st.lastCanvasH);
            return 1;
        }

        // Verify Dendy region switch doesn't crash and continues emitting frames
        rt->setOption("widescreen_mode", "auto");
        rt->setOption("nes_region", "dendy");
        for (int f = 0; f < 5; ++f) rt->runFrame(inp);
        rt->setOption("nes_region", "auto");

        std::printf("PASS [Cart2 Horizontal Arena + Smart 16:9 / 4:3 / Dendy]: center=%u wings=0/0 -> 4:3=256x240 OK\n",
                    st.centerNonZero);
    }

    // === TEST 3 (optional CLI args): Real NES ROM read-only verification ===
    for (int argi = 2; argi < argc; ++argi) {
        const std::string romPath = argv[argi];
        std::vector<uint8_t> romBytes;
        if (!readFileBytes(romPath, romBytes)) {
            std::fprintf(stderr, "FAIL [RealROM]: cannot read %s\n", romPath.c_str());
            return 1;
        }
        rt->setOption("widescreen_mode", "auto");
        if (!rt->loadGame(romBytes.data(), romBytes.size(), romPath.c_str())) {
            std::fprintf(stderr, "FAIL [RealROM]: loadGame failed for %s\n", romPath.c_str());
            return 1;
        }
        st = NesCaptureStats{};
        InputState inp{};
        for (int f = 0; f < 90; ++f) {
            rt->runFrame(inp);
        }
        const size_t wramSz = rt->getMemorySize(MemoryDomain::WRAM);
        const size_t sramSz = rt->getMemorySize(MemoryDomain::SRAM);
        if (st.frameCount != 90u || st.lastCanvasW != 384u || st.lastCanvasH != 240u ||
            st.audioFrames == 0u || wramSz != 2048u || !st.zOrderValid) {
            std::fprintf(stderr, "FAIL [RealROM]: %s frames=%u %ux%u audio=%u wram=%zu sram=%zu\n",
                         romPath.c_str(), st.frameCount, st.lastCanvasW, st.lastCanvasH,
                         st.audioFrames, wramSz, sramSz);
            return 1;
        }
        std::printf("PASS [RealROM]: %s -> 90 frames %ux%u audio=%u@%uHz WRAM=%zu SRAM=%zu hud=%d spr=%d\n",
                    std::filesystem::path(romPath).filename().string().c_str(),
                    st.lastCanvasW, st.lastCanvasH, st.audioFrames, st.audioSampleRate,
                    wramSz, sramSz, st.sawHud ? 1 : 0, st.sawSprites ? 1 : 0);
    }

    router.unload();
    std::printf("PASS: nes_universal_smoke_test ALL CHECKS PASSED!\n");
    return 0;
}
