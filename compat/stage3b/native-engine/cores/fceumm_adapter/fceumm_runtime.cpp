#include "bitprism_runtime.h"
#include "cores/ppu_tap/prism_ppu_tap.h"
#include "fceumm_prism_tap.h"

#include <libretro.h>

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#ifndef RETRO_ENVIRONMENT_GET_TARGET_SAMPLE_RATE
#define RETRO_ENVIRONMENT_GET_TARGET_SAMPLE_RATE (81 | RETRO_ENVIRONMENT_EXPERIMENTAL)
#endif

extern "C" {

// FCEUmm internal palette, PPU, VRAM, OAM, and FDS symbols (linked in same DSO)
struct FceuPalEntry {
    uint8_t r;
    uint8_t g;
    uint8_t b;
};

extern FceuPalEntry* palo;
extern uint8_t NTARAM[0x800];
extern uint8_t PALRAM[0x20];
extern uint8_t UPALRAM[0x03];
extern uint8_t SPRAM[0x100];
extern uint8_t PPU[4];
extern uint8_t* vnapage[4];
extern uint8_t* VPage[8];
extern uint8_t* MMC5SPRVPage[8];
extern uint8_t* MMC5BGVPage[8];
extern int MMC5Hack;

extern void FCEU_FDSEject(void);
extern void FCEU_FDSSelect(void);
extern void FCEU_FDSInsert(int oride);

} // extern "C"

namespace {

enum class WidescreenMode : uint8_t {
    Auto     = 0, // Smart 16:9 (384x240): extends wings on Vert/4-Screen, obsidian wings on Horiz/1-Screen
    Extended = 1, // Force extended nametable wings (384x240)
    Mode4_3  = 2  // Classic 4:3 (256x240)
};

struct LineScrollSnap {
    uint16_t refreshAddr = 0;
    uint8_t  xOffset     = 0;
    uint8_t  ppu0        = 0;
    uint8_t  ppu1        = 0;
    uint8_t  valid       = 0;
    uint8_t  hasHorizDistinctNt = 0;
};

inline uint8_t classifyNesTileMaterial(uint8_t r, uint8_t g, uint8_t b) {
    if (b > static_cast<int>(r) + 42 && b >= g && b >= 85u) {
        return static_cast<uint8_t>(bitprism::MaterialTag::WaterReflective);
    }
    if (r >= 185u && r > static_cast<int>(g) + 55 && b < 50u) {
        return static_cast<uint8_t>(bitprism::MaterialTag::LavaEmissive);
    }
    if (g > static_cast<int>(r) + 26 && g > static_cast<int>(b) + 26 && g >= 72u) {
        return static_cast<uint8_t>(bitprism::MaterialTag::FoliageWind);
    }
    if (static_cast<uint32_t>(r) + static_cast<uint32_t>(g) + static_cast<uint32_t>(b) <= 62u) {
        return static_cast<uint8_t>(bitprism::MaterialTag::SolidOccluder);
    }
    return static_cast<uint8_t>(bitprism::MaterialTag::Default);
}

inline void decodeNesPaletteRgb(uint8_t palEntry, uint8_t ppu1, uint8_t& outR, uint8_t& outG, uint8_t& outB) {
    const uint8_t idx = (ppu1 & 0x01u) ? static_cast<uint8_t>(palEntry & 0x30u)
                                       : static_cast<uint8_t>(palEntry & 0x3Fu);
    if (palo) {
        const FceuPalEntry c = palo[idx];
        outR = c.r;
        outG = c.g;
        outB = c.b;
    } else {
        outR = outG = outB = 0u;
    }
}

inline uint32_t packAmbientWing(uint8_t r, uint8_t g, uint8_t b) {
    // Subtle obsidian-tinted ambient border (22% of backdrop + deep slate base)
    const uint8_t ar = static_cast<uint8_t>(std::min<int>(255, 5 + (r * 56) / 255));
    const uint8_t ag = static_cast<uint8_t>(std::min<int>(255, 7 + (g * 56) / 255));
    const uint8_t ab = static_cast<uint8_t>(std::min<int>(255, 13 + (b * 64) / 255));
    return bitprism::ppu::packRgba8888(ar, ag, ab, 255u);
}

std::string deriveNesSaveKey(const char* romPath) {
    std::string base = (romPath && romPath[0]) ? std::string(romPath) : "nes_cartridge";
    const size_t slash = base.find_last_of("/\\:");
    if (slash != std::string::npos) base = base.substr(slash + 1);
    const size_t dot = base.find_last_of('.');
    if (dot != std::string::npos) base = base.substr(0, dot);

    std::string clean;
    clean.reserve(base.size());
    for (unsigned char c : base) {
        if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
            (c >= '0' && c <= '9') || c == '_' || c == '-') {
            clean.push_back(static_cast<char>(c));
        } else if (c == ' ') {
            clean.push_back('_');
        }
    }
    return clean.empty() ? "nes_cartridge" : clean;
}

class FceummPrismRuntime final : public bitprism::IRuntime {
public:
    static FceummPrismRuntime* s_active;

    FceummPrismRuntime() {
        m_tap.allocate();
        m_audioBuffer.reserve(4096);
    }

    ~FceummPrismRuntime() override {
        shutdown();
    }

    bitprism::RuntimeInfo getInfo() const override {
        return bitprism::RuntimeInfo{
            "fceumm_prism",
            "FCEUmm Prism (NES / Dendy / FDS)",
            "0.99.1-prism",
            bitprism::RuntimeType::Emulator,
            bitprism::CAP_WIDESCREEN |
            bitprism::CAP_HD_PACKS |
            bitprism::CAP_LAYERED_RENDER |
            bitprism::CAP_SAVE_STATES |
            bitprism::CAP_MODS_SUPPORTED |
            bitprism::CAP_MEMORY_ACCESS
        };
    }

    bool init(const bitprism::RuntimeConfig& config, const bitprism::HostCallbacks& callbacks) override {
        m_callbacks        = callbacks;
        m_saveDir          = config.saveDir ? config.saveDir : "";
        m_enableWidescreen = config.enableWidescreen;
        m_dualScreenActive = config.dualScreenActive;
        m_widescreenMode   = m_enableWidescreen ? WidescreenMode::Auto : WidescreenMode::Mode4_3;
        m_regionOpt        = "Auto";
        m_varsDirty        = false;

        if (!m_saveDir.empty()) {
            std::error_code ec;
            std::filesystem::create_directories(m_saveDir, ec);
        }

        s_active = this;
        if (!m_retroInited) {
            retro_set_environment(&FceummPrismRuntime::onEnviron);
            retro_set_video_refresh(&FceummPrismRuntime::onVideoRefresh);
            retro_set_audio_sample(&FceummPrismRuntime::onAudioSample);
            retro_set_audio_sample_batch(&FceummPrismRuntime::onAudioBatch);
            retro_set_input_poll(&FceummPrismRuntime::onInputPoll);
            retro_set_input_state(&FceummPrismRuntime::onInputState);
            retro_init();
            m_retroInited = true;
        }

        logMsg(0, "FceummPrismRuntime initialized (widescreen=%d, region=%s)",
               m_enableWidescreen ? 1 : 0, m_regionOpt.c_str());
        return true;
    }

    bool loadGame(const uint8_t* romData, size_t romSize, const char* romPath) override {
        if (!m_retroInited || !romData || romSize < 16u) {
            logMsg(2, "FceummPrismRuntime::loadGame invalid ROM buffer (%zu bytes)", romSize);
            return false;
        }

        s_active = this;
        if (m_loaded) {
            flushSramToDisk();
            retro_unload_game();
            m_loaded = false;
        }

        m_romCopy.assign(romData, romData + romSize);
        m_romVirtualPath = (romPath && romPath[0]) ? std::string(romPath) : "cartridge.nes";
        m_saveKey = deriveNesSaveKey(m_romVirtualPath.c_str());

        retro_game_info info{};
        info.path = m_romVirtualPath.c_str();
        info.data = m_romCopy.data();
        info.size = m_romCopy.size();
        info.meta = nullptr;

        if (!retro_load_game(&info)) {
            logMsg(2, "FCEUmm retro_load_game failed for %s (%zu bytes)",
                   m_romVirtualPath.c_str(), romSize);
            m_romCopy.clear();
            return false;
        }

        retro_set_controller_port_device(0, RETRO_DEVICE_JOYPAD);

        retro_system_av_info av{};
        retro_get_system_av_info(&av);
        if (av.timing.sample_rate >= 8000.0 && av.timing.sample_rate <= 192000.0) {
            m_sampleRate = static_cast<uint32_t>(std::llround(av.timing.sample_rate));
        } else {
            m_sampleRate = 48000u;
        }

        m_loaded = true;
        m_frameCounter = 0;
        m_fdsReinsertCountdown = 0;
        loadSramFromDisk();

        logMsg(0, "FCEUmm loaded '%s' (audio=%u Hz, SRAM=%zu B, WRAM=%zu B)",
               m_saveKey.c_str(), m_sampleRate,
               getMemorySize(bitprism::MemoryDomain::SRAM),
               getMemorySize(bitprism::MemoryDomain::WRAM));
        return true;
    }

    void runFrame(const bitprism::InputState& input) override {
        if (!m_loaded || !m_retroInited) return;

        s_active = this;
        m_input = input;
        m_audioBuffer.clear();

        if (m_fdsReinsertCountdown > 0) {
            --m_fdsReinsertCountdown;
            if (m_fdsReinsertCountdown == 0) {
                FCEU_FDSInsert(0);
            }
        }

        const uint32_t targetW = currentCanvasWidth();
        m_activeCanvasW = targetW;
        m_activeOffsetX = (targetW == 384u) ? 64u : 0u;
        m_lineSnaps.fill(LineScrollSnap{});
        m_tap.beginFrame(targetW, 240u);

        retro_run();

        finalizeAndEmitScene();

        if (!m_audioBuffer.empty() && m_callbacks.onAudioSamples) {
            m_callbacks.onAudioSamples(
                m_audioBuffer.data(),
                m_audioBuffer.size() / 2u,
                m_sampleRate,
                m_callbacks.userData);
        }

        ++m_frameCounter;
        if ((m_frameCounter % 180u) == 0u) {
            flushSramToDisk();
        }
    }

    void reset() override {
        if (!m_loaded || !m_retroInited) return;
        s_active = this;
        retro_reset();
    }

    void shutdown() override {
        if (m_loaded) {
            s_active = this;
            flushSramToDisk();
            retro_unload_game();
            m_loaded = false;
        }
        if (m_retroInited) {
            s_active = this;
            retro_deinit();
            m_retroInited = false;
        }
        if (s_active == this) {
            s_active = nullptr;
        }
        m_romCopy.clear();
    }

    void setOption(const char* key, const char* value) override {
        if (!key || !value) return;
        const std::string k(key);
        const std::string v(value);

        if (k == "widescreen_mode") {
            if (v == "4_3" || v == "4:3" || v == "off") {
                m_widescreenMode = WidescreenMode::Mode4_3;
                m_enableWidescreen = false;
            } else if (v == "extended" || v == "full" || v == "16_9") {
                m_widescreenMode = WidescreenMode::Extended;
                m_enableWidescreen = true;
            } else {
                m_widescreenMode = WidescreenMode::Auto;
                m_enableWidescreen = true;
            }
        } else if (k == "nes_region") {
            if (v == "ntsc" || v == "NTSC") m_regionOpt = "NTSC";
            else if (v == "dendy" || v == "Dendy") m_regionOpt = "Dendy";
            else if (v == "pal" || v == "PAL") m_regionOpt = "PAL";
            else m_regionOpt = "Auto";
            m_varsDirty = true;
        } else if (k == "dual_screen_active") {
            m_dualScreenActive = (v == "1" || v == "true");
        } else if (k == "save_state_slot") {
            const int slot = std::atoi(v.c_str());
            if (slot >= 1 && slot <= 9) {
                saveStateToSlot(slot);
            }
        } else if (k == "load_state_slot") {
            const int slot = std::atoi(v.c_str());
            if (slot >= 1 && slot <= 9) {
                loadStateFromSlot(slot);
            }
        } else if (k == "fds_flip_disk") {
            if (m_loaded && (v == "1" || v == "true")) {
                s_active = this;
                FCEU_FDSEject();
                FCEU_FDSSelect();
                m_fdsReinsertCountdown = 15;
                logMsg(0, "FDS disk side flipped; auto-reinserting in 15 frames");
            }
        }
    }

    size_t getMemorySize(bitprism::MemoryDomain domain) const override {
        if (!m_loaded) return 0;
        switch (domain) {
            case bitprism::MemoryDomain::WRAM:  return retro_get_memory_size(RETRO_MEMORY_SYSTEM_RAM);
            case bitprism::MemoryDomain::SRAM:  return retro_get_memory_size(RETRO_MEMORY_SAVE_RAM);
            case bitprism::MemoryDomain::VRAM:  return sizeof(NTARAM);
            case bitprism::MemoryDomain::OAM:   return sizeof(SPRAM);
            case bitprism::MemoryDomain::CGRAM: return sizeof(PALRAM);
        }
        return 0;
    }

    size_t readMemory(bitprism::MemoryDomain domain, uint32_t address,
                      uint8_t* outBuffer, size_t size) const override {
        if (!m_loaded || !outBuffer || size == 0) return 0;
        const uint8_t* base = nullptr;
        size_t total = 0;
        if (!resolveMemoryPtr(domain, &base, &total) || !base || address >= total) return 0;
        const size_t n = std::min(size, total - static_cast<size_t>(address));
        std::memcpy(outBuffer, base + address, n);
        return n;
    }

    size_t writeMemory(bitprism::MemoryDomain domain, uint32_t address,
                       const uint8_t* inBuffer, size_t size) override {
        if (!m_loaded || !inBuffer || size == 0) return 0;
        uint8_t* base = nullptr;
        size_t total = 0;
        if (!resolveMemoryPtrMut(domain, &base, &total) || !base || address >= total) return 0;
        const size_t n = std::min(size, total - static_cast<size_t>(address));
        std::memcpy(base + address, inBuffer, n);
        return n;
    }

    size_t getSaveDataSize() const override {
        return getMemorySize(bitprism::MemoryDomain::SRAM);
    }

    bool exportSaveData(uint8_t* outBuffer, size_t maxSize) const override {
        if (!m_loaded || !outBuffer) return false;
        const size_t sz = getSaveDataSize();
        if (sz == 0 || maxSize < sz) return false;
        const void* ptr = retro_get_memory_data(RETRO_MEMORY_SAVE_RAM);
        if (!ptr) return false;
        std::memcpy(outBuffer, ptr, sz);
        return true;
    }

    bool importSaveData(const uint8_t* inBuffer, size_t size) override {
        if (!m_loaded || !inBuffer) return false;
        const size_t sz = getSaveDataSize();
        if (sz == 0 || size < sz) return false;
        void* ptr = retro_get_memory_data(RETRO_MEMORY_SAVE_RAM);
        if (!ptr) return false;
        std::memcpy(ptr, inBuffer, sz);
        flushSramToDisk();
        return true;
    }

    // --- PPU Z-Tap hooks invoked from build-dir patched src/ppu.c ---
    void onResetRl(int line, uint32_t refreshAddr, uint8_t xOffset, uint8_t ppu0, uint8_t ppu1) {
        if (line < 0 || line >= 240) return;
        auto& snap = m_lineSnaps[static_cast<size_t>(line)];
        snap.refreshAddr = static_cast<uint16_t>(refreshAddr & 0x7FFFu);
        snap.xOffset     = static_cast<uint8_t>(xOffset & 7u);
        snap.ppu0        = ppu0;
        snap.ppu1        = ppu1;
        snap.valid       = 1u;
        snap.hasHorizDistinctNt =
            ((vnapage[0] != vnapage[1]) || (vnapage[2] != vnapage[3])) ? 1u : 0u;
    }

    void onPictureDone(int line, const uint8_t* bgTarget, const uint8_t* sprLineBuf,
                       int sprXMin, int sprXMax) {
        if (line < 0 || line >= 240 || !bgTarget) return;

        const uint32_t w  = m_activeCanvasW;
        const uint32_t ox = m_activeOffsetX;
        const LineScrollSnap snap = m_lineSnaps[static_cast<size_t>(line)];
        const uint8_t ppu1 = snap.valid ? snap.ppu1 : PPU[1];

        uint8_t bgR = 0, bgG = 0, bgB = 0;
        decodeNesPaletteRgb(PALRAM[0], ppu1, bgR, bgG, bgB);
        const uint32_t backdropRgba    = bitprism::ppu::packRgba8888(bgR, bgG, bgB, 255u);
        const uint32_t ambientWingRgba = packAmbientWing(bgR, bgG, bgB);

        const bool extendWings = (w == 384u) && snap.valid && ((ppu1 & 0x08u) != 0u) &&
            (m_widescreenMode == WidescreenMode::Extended ||
             (m_widescreenMode == WidescreenMode::Auto && snap.hasHorizDistinctNt != 0u));

        // 1. Fill BackdropFar across the entire scanline
        auto& farBand = m_tap.bands[static_cast<size_t>(bitprism::ppu::PrismBand::BackdropFar)];
        farBand.active = true;
        uint32_t* farRow = farBand.rgba.data() + static_cast<size_t>(line) * w;
        if (w == 384u) {
            const uint32_t wingBg = extendWings ? backdropRgba : ambientWingRgba;
            std::fill_n(farRow, 64u, wingBg);
            std::fill_n(farRow + 64u, 256u, backdropRgba);
            std::fill_n(farRow + 320u, 64u, wingBg);
        } else {
            std::fill_n(farRow, 256u, backdropRgba);
        }

        // 2. Center 256px unoccluded background tiles -> WorldLow (opaque only; colour-0 stays alpha=0)
        auto& worldBand = m_tap.bands[static_cast<size_t>(bitprism::ppu::PrismBand::WorldLow)];
        worldBand.active = true;
        uint32_t* worldRow = worldBand.rgba.data() + static_cast<size_t>(line) * w;
        uint8_t*  matRow   = worldBand.materials.data() + static_cast<size_t>(line) * w;

        if ((ppu1 & 0x08u) != 0u) {
            for (uint32_t x = 0; x < 256u; ++x) {
                const uint8_t raw = bgTarget[x];
                if ((raw & 0x40u) != 0u) {
                    // Colour-0 transparent pixel: keep WorldLow alpha=0 so BackdropFar & behind-BG sprites show through!
                    continue;
                }
                uint8_t r = 0, g = 0, b = 0;
                decodeNesPaletteRgb(raw & 0x3Fu, ppu1, r, g, b);
                worldRow[ox + x] = bitprism::ppu::packRgba8888(r, g, b, 255u);
                matRow[ox + x]   = classifyNesTileMaterial(r, g, b);
            }
        }

        // 3. Smart 16:9 Widescreen wings (-64..-1 and 256..319) using live scanline VPage / MMC5BGVPage
        if (extendWings) {
            const uint32_t v0       = snap.refreshAddr;
            const uint32_t coarseX0 = v0 & 0x1Fu;
            const uint32_t coarseY  = (v0 >> 5) & 0x1Fu;
            const uint32_t ntX0     = (v0 >> 10) & 1u;
            const uint32_t ntY      = (v0 >> 11) & 1u;
            const uint32_t fineY    = (v0 >> 12) & 7u;
            const uint32_t bgPatBase = (snap.ppu0 & 0x10u) ? 0x1000u : 0x0000u;
            const int baseWorldX = static_cast<int>((ntX0 << 8) | (coarseX0 << 3) | (snap.xOffset & 7u));

            uint8_t* const* pageTbl = (MMC5Hack && (snap.ppu0 & 0x20u)) ? MMC5BGVPage : VPage;

            auto sampleWingCol = [&](int dx, uint32_t dstX) {
                const int wx = (baseWorldX + dx + 512) & 511;
                const uint32_t nt = (ntY << 1) | static_cast<uint32_t>((wx >> 8) & 1);
                const uint8_t* ntPtr = vnapage[nt];
                if (!ntPtr) return;

                const uint32_t tx = static_cast<uint32_t>((wx >> 3) & 31);
                const uint32_t bitShift = static_cast<uint32_t>(7 - (wx & 7));

                const uint8_t tileIdx = ntPtr[(coarseY << 5) + tx];
                const uint8_t attrByte = ntPtr[0x3C0u + ((coarseY >> 2) << 3) + (tx >> 2)];
                const uint8_t attrShift = static_cast<uint8_t>(((coarseY & 2u) << 1) | (tx & 2u));
                const uint8_t palHi = static_cast<uint8_t>(((attrByte >> attrShift) & 3u) << 2);

                const uint32_t chrAddr = bgPatBase + (static_cast<uint32_t>(tileIdx) << 4) + fineY;
                // CRITICAL FCEUmm pointer rule (src/ppu.c:151): VPage[V >> 10] is pre-biased by -(page << 10)!
                const uint8_t* chrBase = pageTbl[(chrAddr >> 10) & 7u];
                if (!chrBase) return;
                const uint8_t* chrPtr = &chrBase[chrAddr];

                const uint8_t p0 = (chrPtr[0] >> bitShift) & 1u;
                const uint8_t p1 = (chrPtr[8] >> bitShift) & 1u;
                const uint8_t pix = static_cast<uint8_t>(p0 | (p1 << 1));
                if (pix == 0u) return;

                const uint8_t palEntry = PALRAM[palHi | pix];
                uint8_t r = 0, g = 0, b = 0;
                decodeNesPaletteRgb(palEntry, ppu1, r, g, b);
                worldRow[dstX] = bitprism::ppu::packRgba8888(r, g, b, 255u);
                matRow[dstX]   = classifyNesTileMaterial(r, g, b);
            };

            if (coarseY < 30u) {
                for (int dx = -64; dx < 0; ++dx) {
                    sampleWingCol(dx, static_cast<uint32_t>(64 + dx));
                }
                for (int dx = 256; dx < 320; ++dx) {
                    sampleWingCol(dx, static_cast<uint32_t>(64 + dx));
                }
            }
        }

        // 4. Unoccluded Sprites: behind-BG (SP_BACK bit 6) -> BackdropFar, foreground -> MainSprites
        if (sprLineBuf) {
            const int leftClip = (ppu1 & 0x04u) ? 0 : 8;
            const int minCol = std::max(leftClip, sprXMin);
            const int maxCol = std::min(256, sprXMax);
            auto& sprBand = m_tap.bands[static_cast<size_t>(bitprism::ppu::PrismBand::MainSprites)];
            uint32_t* sprRow = sprBand.rgba.data() + static_cast<size_t>(line) * w;

            for (int x = minCol; x < maxCol; ++x) {
                const uint8_t s = sprLineBuf[x];
                if ((s & 0x80u) != 0u) continue;
                uint8_t r = 0, g = 0, b = 0;
                decodeNesPaletteRgb(s & 0x3Fu, ppu1, r, g, b);
                const uint32_t rgba = bitprism::ppu::packRgba8888(r, g, b, 255u);
                if ((s & 0x40u) != 0u) {
                    // Behind-BG sprite sits on BackdropFar so WorldLow opaque pixels naturally occlude it
                    farRow[ox + static_cast<uint32_t>(x)] = rgba;
                } else {
                    sprBand.active = true;
                    sprRow[ox + static_cast<uint32_t>(x)] = rgba;
                }
            }
        }
    }

private:
    uint32_t currentCanvasWidth() const {
        if (!m_enableWidescreen || m_widescreenMode == WidescreenMode::Mode4_3) {
            return 256u;
        }
        return 384u;
    }

    bool resolveMemoryPtr(bitprism::MemoryDomain domain, const uint8_t** outPtr, size_t* outSize) const {
        switch (domain) {
            case bitprism::MemoryDomain::WRAM:
                *outPtr  = static_cast<const uint8_t*>(retro_get_memory_data(RETRO_MEMORY_SYSTEM_RAM));
                *outSize = retro_get_memory_size(RETRO_MEMORY_SYSTEM_RAM);
                return *outPtr != nullptr && *outSize > 0;
            case bitprism::MemoryDomain::SRAM:
                *outPtr  = static_cast<const uint8_t*>(retro_get_memory_data(RETRO_MEMORY_SAVE_RAM));
                *outSize = retro_get_memory_size(RETRO_MEMORY_SAVE_RAM);
                return *outPtr != nullptr && *outSize > 0;
            case bitprism::MemoryDomain::VRAM:
                *outPtr  = NTARAM;
                *outSize = sizeof(NTARAM);
                return true;
            case bitprism::MemoryDomain::OAM:
                *outPtr  = SPRAM;
                *outSize = sizeof(SPRAM);
                return true;
            case bitprism::MemoryDomain::CGRAM:
                *outPtr  = PALRAM;
                *outSize = sizeof(PALRAM);
                return true;
        }
        return false;
    }

    bool resolveMemoryPtrMut(bitprism::MemoryDomain domain, uint8_t** outPtr, size_t* outSize) {
        const uint8_t* cptr = nullptr;
        if (!resolveMemoryPtr(domain, &cptr, outSize)) return false;
        *outPtr = const_cast<uint8_t*>(cptr);
        return true;
    }

    void detectAndPromoteHudSplits() {
        const uint32_t w  = m_activeCanvasW;
        const uint32_t ox = m_activeOffsetX;

        std::array<int, 240> scrollX{};
        std::array<int, 240> ntIdx{};
        std::array<bool, 240> bgOn{};

        for (int y = 0; y < 240; ++y) {
            const auto& s = m_lineSnaps[static_cast<size_t>(y)];
            bgOn[static_cast<size_t>(y)] = (s.valid != 0u) && ((s.ppu1 & 0x08u) != 0u);
            scrollX[static_cast<size_t>(y)] = static_cast<int>(
                (((s.refreshAddr >> 10) & 1u) << 8) |
                ((s.refreshAddr & 0x1Fu) << 3) |
                (s.xOffset & 7u));
            ntIdx[static_cast<size_t>(y)] = static_cast<int>((s.refreshAddr >> 10) & 3u);
        }

        // World-locked camera scroll from center scanline y=120
        auto& worldBand = m_tap.bands[static_cast<size_t>(bitprism::ppu::PrismBand::WorldLow)];
        const auto& mid = m_lineSnaps[120];
        if (mid.valid) {
            worldBand.scrollX = static_cast<float>(scrollX[120]);
            const int midScrollY = static_cast<int>(
                (((mid.refreshAddr >> 11) & 1u) * 240u) +
                (((mid.refreshAddr >> 5) & 0x1Fu) * 8u) +
                ((mid.refreshAddr >> 12) & 7u));
            worldBand.scrollY = static_cast<float>(midScrollY);
        }

        auto scrollDiff = [](int a, int b) -> int {
            int d = std::abs(a - b) & 511;
            return (d > 256) ? (512 - d) : d;
        };

        int hudTopEnd = -1;
        if (bgOn[12]) {
            const int topSx = scrollX[12];
            const int topNt = ntIdx[12];
            bool topConstant = true;
            for (int y = 16; y <= 60; ++y) {
                if (!bgOn[static_cast<size_t>(y)]) continue;
                const bool jumped = (scrollDiff(scrollX[static_cast<size_t>(y)], topSx) >= 2) ||
                                    (ntIdx[static_cast<size_t>(y)] != topNt);
                if (jumped) {
                    // Verify at least 16 lines below stay at a distinct playfield scroll
                    int sustained = 0;
                    for (int k = y + 2; k <= std::min(230, y + 34); ++k) {
                        if (bgOn[static_cast<size_t>(k)] &&
                            (scrollDiff(scrollX[static_cast<size_t>(k)], topSx) >= 2 ||
                             ntIdx[static_cast<size_t>(k)] != topNt)) {
                            ++sustained;
                        }
                    }
                    if (topConstant && sustained >= 16) {
                        hudTopEnd = y - 1;
                    }
                    break;
                }
                if (scrollDiff(scrollX[static_cast<size_t>(y)], topSx) > 1) {
                    topConstant = false;
                    break;
                }
            }
        }

        int hudBotStart = 240;
        if (bgOn[224]) {
            const int botSx = scrollX[224];
            const int botNt = ntIdx[224];
            bool botConstant = true;
            for (int y = 220; y >= 176; --y) {
                if (!bgOn[static_cast<size_t>(y)]) continue;
                const bool jumped = (scrollDiff(scrollX[static_cast<size_t>(y)], botSx) >= 2) ||
                                    (ntIdx[static_cast<size_t>(y)] != botNt);
                if (jumped) {
                    int sustained = 0;
                    for (int k = y - 2; k >= std::max(64, y - 34); --k) {
                        if (bgOn[static_cast<size_t>(k)] &&
                            (scrollDiff(scrollX[static_cast<size_t>(k)], botSx) >= 2 ||
                             ntIdx[static_cast<size_t>(k)] != botNt)) {
                            ++sustained;
                        }
                    }
                    if (botConstant && sustained >= 16) {
                        hudBotStart = y + 1;
                    }
                    break;
                }
                if (scrollDiff(scrollX[static_cast<size_t>(y)], botSx) > 1) {
                    botConstant = false;
                    break;
                }
            }
        }

        if (hudTopEnd < 0 && hudBotStart >= 240) return;

        auto& farBand = m_tap.bands[static_cast<size_t>(bitprism::ppu::PrismBand::BackdropFar)];
        auto& sprBand = m_tap.bands[static_cast<size_t>(bitprism::ppu::PrismBand::MainSprites)];
        auto& hudBand = m_tap.bands[static_cast<size_t>(bitprism::ppu::PrismBand::HudOverlay)];

        uint8_t bgR = 0, bgG = 0, bgB = 0;
        decodeNesPaletteRgb(PALRAM[0], PPU[1], bgR, bgG, bgB);
        const uint32_t ambientWing = packAmbientWing(bgR, bgG, bgB);

        auto promoteRow = [&](int y) {
            const size_t rowOff = static_cast<size_t>(y) * w;
            uint32_t* farRow   = farBand.rgba.data() + rowOff;
            uint32_t* worldRow = worldBand.rgba.data() + rowOff;
            uint8_t*  matRow   = worldBand.materials.data() + rowOff;
            uint32_t* sprRow   = sprBand.rgba.data() + rowOff;
            uint32_t* hudRow   = hudBand.rgba.data() + rowOff;

            for (uint32_t x = 0; x < 256u; ++x) {
                const uint32_t dstX = ox + x;
                const uint32_t px = (sprRow[dstX] != 0u) ? sprRow[dstX] : worldRow[dstX];
                if (px != 0u) {
                    hudBand.active = true;
                    hudRow[dstX] = px;
                }
            }

            // Clear world/sprite pixels on HUD rows & clean side wings to obsidian ambient
            std::fill_n(worldRow, w, 0u);
            std::fill_n(matRow, w, static_cast<uint8_t>(bitprism::MaterialTag::Default));
            std::fill_n(sprRow, w, 0u);
            if (w == 384u) {
                std::fill_n(farRow, 64u, ambientWing);
                std::fill_n(farRow + 320u, 64u, ambientWing);
            }
        };

        for (int y = 0; y <= hudTopEnd; ++y) {
            promoteRow(y);
        }
        for (int y = hudBotStart; y < 240; ++y) {
            promoteRow(y);
        }
    }

    uint32_t collectOamPointLights(std::array<bitprism::PointLight2D, 10>& outLights) const {
        uint32_t count = 0;
        const float ox = static_cast<float>(m_activeOffsetX);

        for (int i = 0; i < 64 && count < outLights.size(); ++i) {
            const uint8_t sy   = SPRAM[i * 4 + 0];
            const uint8_t attr = SPRAM[i * 4 + 2];
            const uint8_t sx   = SPRAM[i * 4 + 3];
            if (sy >= 232u) continue;

            const uint8_t palBase = static_cast<uint8_t>(0x10u + ((attr & 3u) << 2));
            bool emits = false;
            float lr = 1.0f, lg = 0.7f, lb = 0.3f;

            for (int c = 1; c <= 3; ++c) {
                uint8_t r = 0, g = 0, b = 0;
                decodeNesPaletteRgb(PALRAM[palBase + c], PPU[1], r, g, b);
                if (r >= 210u && g >= 70u && b < 110u) {
                    emits = true;
                    lr = r / 255.0f;
                    lg = g / 255.0f;
                    lb = std::max(0.15f, b / 255.0f);
                    break;
                }
                if (b >= 210u && g >= 160u && r < 120u) {
                    emits = true;
                    lr = std::max(0.20f, r / 255.0f);
                    lg = g / 255.0f;
                    lb = b / 255.0f;
                    break;
                }
            }
            if (!emits) continue;

            const float lx = ox + static_cast<float>(sx) + 4.0f;
            const float ly = static_cast<float>(sy) + 5.0f;

            bool merged = false;
            for (uint32_t j = 0; j < count; ++j) {
                const float dx = outLights[j].x - lx;
                const float dy = outLights[j].y - ly;
                if (dx * dx + dy * dy < 16.0f * 16.0f) {
                    merged = true;
                    break;
                }
            }
            if (merged) continue;

            bitprism::PointLight2D light{};
            light.x = lx;
            light.y = ly;
            light.radius = 44.0f;
            light.intensity = 1.15f;
            light.r = lr;
            light.g = lg;
            light.b = lb;
            light.castShadows = true;
            outLights[count++] = light;
        }
        return count;
    }

    void finalizeAndEmitScene() {
        detectAndPromoteHudSplits();

        std::array<bitprism::RenderLayer, bitprism::ppu::kBandCount> layers{};
        const uint32_t layerCount = m_tap.exportRenderLayers(layers);

        std::array<bitprism::PointLight2D, 10> lights{};
        const uint32_t lightCount = collectOamPointLights(lights);

        bitprism::LayeredVideoFrame scene{};
        scene.canvasWidth      = m_activeCanvasW;
        scene.canvasHeight     = 240u;
        scene.layers           = layers.data();
        scene.layerCount       = layerCount;
        scene.lights           = lightCount ? lights.data() : nullptr;
        scene.lightCount       = lightCount;
        scene.ambientR         = 0.90f;
        scene.ambientG         = 0.93f;
        scene.ambientB         = 0.98f;
        scene.ambientIntensity = 0.94f;

        if (m_callbacks.onLayeredFrame) {
            m_callbacks.onLayeredFrame(scene, m_callbacks.userData);
        }
    }

    std::string buildSramFilePath() const {
        if (m_saveDir.empty() || m_saveKey.empty()) return {};
        return m_saveDir + "/" + m_saveKey + ".sav";
    }

    std::string buildStateSlotPath(int slot) const {
        if (m_saveDir.empty() || m_saveKey.empty()) return {};
        return m_saveDir + "/" + m_saveKey + ".slot" + std::to_string(slot) + ".state";
    }

    void loadSramFromDisk() {
        const size_t sz = getSaveDataSize();
        const std::string path = buildSramFilePath();
        if (sz == 0 || path.empty()) return;
        std::ifstream f(path, std::ios::binary);
        if (!f.is_open()) return;
        std::vector<uint8_t> buf(sz);
        f.read(reinterpret_cast<char*>(buf.data()), static_cast<std::streamsize>(sz));
        if (static_cast<size_t>(f.gcount()) == sz) {
            if (void* ptr = retro_get_memory_data(RETRO_MEMORY_SAVE_RAM)) {
                std::memcpy(ptr, buf.data(), sz);
                m_lastSavedSram = buf;
                logMsg(0, "Loaded NES SRAM (%zu B) from %s", sz, path.c_str());
            }
        }
    }

    void flushSramToDisk() {
        const size_t sz = getSaveDataSize();
        const std::string path = buildSramFilePath();
        if (sz == 0 || path.empty()) return;
        const uint8_t* ptr = static_cast<const uint8_t*>(retro_get_memory_data(RETRO_MEMORY_SAVE_RAM));
        if (!ptr) return;

        if (m_lastSavedSram.size() == sz && std::memcmp(m_lastSavedSram.data(), ptr, sz) == 0) {
            return;
        }
        std::ofstream f(path, std::ios::binary | std::ios::trunc);
        if (f.is_open()) {
            f.write(reinterpret_cast<const char*>(ptr), static_cast<std::streamsize>(sz));
            m_lastSavedSram.assign(ptr, ptr + sz);
        }
    }

    bool saveStateToSlot(int slot) {
        if (!m_loaded) return false;
        s_active = this;
        const size_t sz = retro_serialize_size();
        if (sz == 0) return false;
        std::vector<uint8_t> state(sz);
        if (!retro_serialize(state.data(), sz)) {
            logMsg(2, "retro_serialize failed for slot %d", slot);
            return false;
        }
        m_memStateSlots[static_cast<size_t>(slot % 10)] = state;
        const std::string path = buildStateSlotPath(slot);
        if (!path.empty()) {
            std::ofstream f(path, std::ios::binary | std::ios::trunc);
            if (f.is_open()) {
                f.write(reinterpret_cast<const char*>(state.data()), static_cast<std::streamsize>(sz));
            }
        }
        flushSramToDisk();
        logMsg(0, "Saved NES state slot %d (%zu B)", slot, sz);
        return true;
    }

    bool loadStateFromSlot(int slot) {
        if (!m_loaded) return false;
        s_active = this;
        std::vector<uint8_t> state;
        const std::string path = buildStateSlotPath(slot);
        if (!path.empty()) {
            std::ifstream f(path, std::ios::binary | std::ios::ate);
            if (f.is_open()) {
                const auto fsz = f.tellg();
                if (fsz > 0) {
                    state.resize(static_cast<size_t>(fsz));
                    f.seekg(0, std::ios::beg);
                    f.read(reinterpret_cast<char*>(state.data()), fsz);
                }
            }
        }
        if (state.empty()) {
            state = m_memStateSlots[static_cast<size_t>(slot % 10)];
        }
        if (state.empty()) {
            logMsg(1, "No NES state stored in slot %d", slot);
            return false;
        }
        const bool ok = retro_unserialize(state.data(), state.size());
        logMsg(ok ? 0 : 2, "Loaded NES state slot %d (%zu B): %s", slot, state.size(), ok ? "OK" : "FAIL");
        return ok;
    }

    void logMsg(int level, const char* fmt, ...) const {
        if (!m_callbacks.onLog) return;
        char buf[512];
        va_list ap;
        va_start(ap, fmt);
        std::vsnprintf(buf, sizeof(buf), fmt, ap);
        va_end(ap);
        m_callbacks.onLog(level, buf, m_callbacks.userData);
    }

    // --- Static libretro frontend callbacks ---
    static void onRetroLog(enum retro_log_level level, const char* fmt, ...) {
        auto* self = s_active;
        if (!self || !self->m_callbacks.onLog || !fmt) return;
        char buf[512];
        va_list ap;
        va_start(ap, fmt);
        std::vsnprintf(buf, sizeof(buf), fmt, ap);
        va_end(ap);
        const int bpLvl = (level >= RETRO_LOG_ERROR) ? 2 : (level == RETRO_LOG_WARN ? 1 : 0);
        self->m_callbacks.onLog(bpLvl, buf, self->m_callbacks.userData);
    }

    static bool onEnviron(unsigned cmd, void* data) {
        auto* self = s_active;
        switch (cmd) {
            case RETRO_ENVIRONMENT_GET_LOG_INTERFACE: {
                if (!data) return false;
                auto* cb = static_cast<retro_log_callback*>(data);
                cb->log = &FceummPrismRuntime::onRetroLog;
                return true;
            }
            case RETRO_ENVIRONMENT_SET_PIXEL_FORMAT: {
                if (!data) return false;
                const auto fmt = *static_cast<const retro_pixel_format*>(data);
                return (fmt == RETRO_PIXEL_FORMAT_XRGB8888 || fmt == RETRO_PIXEL_FORMAT_RGB565);
            }
            case RETRO_ENVIRONMENT_GET_SYSTEM_DIRECTORY:
            case RETRO_ENVIRONMENT_GET_SAVE_DIRECTORY: {
                if (!data || !self) return false;
                *static_cast<const char**>(data) = self->m_saveDir.empty() ? "." : self->m_saveDir.c_str();
                return true;
            }
            case RETRO_ENVIRONMENT_GET_INPUT_BITMASKS:
                return true;
            case RETRO_ENVIRONMENT_GET_TARGET_SAMPLE_RATE: {
                if (!data) return false;
                *static_cast<unsigned*>(data) = 48000u;
                return true;
            }
            case RETRO_ENVIRONMENT_GET_VARIABLE_UPDATE: {
                if (!data || !self) return false;
                *static_cast<bool*>(data) = self->m_varsDirty;
                self->m_varsDirty = false;
                return true;
            }
            case RETRO_ENVIRONMENT_GET_VARIABLE: {
                if (!data || !self) return false;
                auto* var = static_cast<retro_variable*>(data);
                if (!var->key) return false;
                const std::string k(var->key);
                if (k == "fceumm_nospritelimit")        { var->value = "enabled"; return true; }
                if (k == "fceumm_region")               { var->value = self->m_regionOpt.c_str(); return true; }
                if (k == "fceumm_sndquality")           { var->value = "High"; return true; }
                if (k == "fceumm_overscan_v_top")       { var->value = "disabled"; return true; }
                if (k == "fceumm_overscan_v_bottom")    { var->value = "disabled"; return true; }
                if (k == "fceumm_overscan_h_left")      { var->value = "disabled"; return true; }
                if (k == "fceumm_overscan_h_right")     { var->value = "disabled"; return true; }
                if (k == "fceumm_up_down_allowed")      { var->value = "disabled"; return true; }
                if (k == "fceumm_turbo_enable")         { var->value = "Player 1"; return true; }
                if (k == "fceumm_turbo_delay")          { var->value = "3"; return true; }
                var->value = nullptr;
                return false;
            }
            case RETRO_ENVIRONMENT_SET_VARIABLES:
            case RETRO_ENVIRONMENT_SET_CORE_OPTIONS:
            case RETRO_ENVIRONMENT_SET_CORE_OPTIONS_INTL:
            case RETRO_ENVIRONMENT_SET_CORE_OPTIONS_V2:
            case RETRO_ENVIRONMENT_SET_CORE_OPTIONS_V2_INTL:
            case RETRO_ENVIRONMENT_SET_CORE_OPTIONS_DISPLAY:
            case RETRO_ENVIRONMENT_SET_CORE_OPTIONS_UPDATE_DISPLAY_CALLBACK:
            case RETRO_ENVIRONMENT_SET_CONTROLLER_INFO:
            case RETRO_ENVIRONMENT_SET_INPUT_DESCRIPTORS:
            case RETRO_ENVIRONMENT_SET_SUPPORT_ACHIEVEMENTS:
            case RETRO_ENVIRONMENT_SET_PERFORMANCE_LEVEL:
            case RETRO_ENVIRONMENT_SET_GEOMETRY:
            case RETRO_ENVIRONMENT_SET_SYSTEM_AV_INFO:
            case RETRO_ENVIRONMENT_SET_MESSAGE:
            case RETRO_ENVIRONMENT_SET_MESSAGE_EXT:
            case RETRO_ENVIRONMENT_SET_CONTENT_INFO_OVERRIDE:
                return true;
            default:
                return false;
        }
    }

    static void onVideoRefresh(const void* /*data*/, unsigned /*width*/, unsigned /*height*/, size_t /*pitch*/) {
        // Layered video is emitted from Prism PPU Z-Tap at end of runFrame()
    }

    static void onAudioSample(int16_t left, int16_t right) {
        auto* self = s_active;
        if (!self) return;
        self->m_audioBuffer.push_back(left);
        self->m_audioBuffer.push_back(right);
    }

    static size_t onAudioBatch(const int16_t* data, size_t frames) {
        auto* self = s_active;
        if (!self || !data || frames == 0) return frames;
        const size_t count = frames * 2u;
        const size_t oldSz = self->m_audioBuffer.size();
        self->m_audioBuffer.resize(oldSz + count);
        std::memcpy(self->m_audioBuffer.data() + oldSz, data, count * sizeof(int16_t));
        return frames;
    }

    static void onInputPoll() {}

    static int16_t onInputState(unsigned port, unsigned device, unsigned /*index*/, unsigned id) {
        auto* self = s_active;
        if (!self || port != 0u || (device & 0xFFu) != RETRO_DEVICE_JOYPAD) return 0;

        const uint32_t b = self->m_input.buttons;
        uint16_t mask = 0u;
        if (b & bitprism::BTN_B)      mask |= static_cast<uint16_t>(1u << RETRO_DEVICE_ID_JOYPAD_B);
        if (b & bitprism::BTN_Y)      mask |= static_cast<uint16_t>(1u << RETRO_DEVICE_ID_JOYPAD_Y);
        if (b & bitprism::BTN_SELECT) mask |= static_cast<uint16_t>(1u << RETRO_DEVICE_ID_JOYPAD_SELECT);
        if (b & bitprism::BTN_START)  mask |= static_cast<uint16_t>(1u << RETRO_DEVICE_ID_JOYPAD_START);
        if ((b & bitprism::BTN_UP) || self->m_input.leftStickY < -12000)
            mask |= static_cast<uint16_t>(1u << RETRO_DEVICE_ID_JOYPAD_UP);
        if ((b & bitprism::BTN_DOWN) || self->m_input.leftStickY > 12000)
            mask |= static_cast<uint16_t>(1u << RETRO_DEVICE_ID_JOYPAD_DOWN);
        if ((b & bitprism::BTN_LEFT) || self->m_input.leftStickX < -12000)
            mask |= static_cast<uint16_t>(1u << RETRO_DEVICE_ID_JOYPAD_LEFT);
        if ((b & bitprism::BTN_RIGHT) || self->m_input.leftStickX > 12000)
            mask |= static_cast<uint16_t>(1u << RETRO_DEVICE_ID_JOYPAD_RIGHT);
        if (b & bitprism::BTN_A)      mask |= static_cast<uint16_t>(1u << RETRO_DEVICE_ID_JOYPAD_A);
        if (b & bitprism::BTN_X)      mask |= static_cast<uint16_t>(1u << RETRO_DEVICE_ID_JOYPAD_X);
        if (b & bitprism::BTN_L)      mask |= static_cast<uint16_t>(1u << RETRO_DEVICE_ID_JOYPAD_L);
        if (b & bitprism::BTN_R)      mask |= static_cast<uint16_t>(1u << RETRO_DEVICE_ID_JOYPAD_R);

        if (id == RETRO_DEVICE_ID_JOYPAD_MASK) {
            return static_cast<int16_t>(mask);
        }
        if (id < 16u) {
            return static_cast<int16_t>((mask >> id) & 1u);
        }
        return 0;
    }

    bitprism::HostCallbacks m_callbacks{};
    bitprism::ppu::PrismPpuTap m_tap;
    std::array<LineScrollSnap, 240> m_lineSnaps{};
    std::vector<int16_t> m_audioBuffer;
    std::vector<uint8_t> m_romCopy;
    std::vector<uint8_t> m_lastSavedSram;
    std::array<std::vector<uint8_t>, 10> m_memStateSlots{};

    bitprism::InputState m_input{};
    std::string m_saveDir;
    std::string m_romVirtualPath;
    std::string m_saveKey;
    std::string m_regionOpt = "Auto";

    WidescreenMode m_widescreenMode = WidescreenMode::Auto;
    uint32_t m_activeCanvasW = 384u;
    uint32_t m_activeOffsetX = 64u;
    uint32_t m_sampleRate = 48000u;
    uint64_t m_frameCounter = 0;
    int m_fdsReinsertCountdown = 0;

    bool m_enableWidescreen = true;
    bool m_dualScreenActive = false;
    bool m_retroInited = false;
    bool m_loaded = false;
    bool m_varsDirty = false;
};

FceummPrismRuntime* FceummPrismRuntime::s_active = nullptr;

} // namespace

extern "C" void prism_fceumm_on_reset_rl(int line, uint32_t refreshAddr, uint8_t xOffset, uint8_t ppu0, uint8_t ppu1) {
    if (FceummPrismRuntime::s_active) {
        FceummPrismRuntime::s_active->onResetRl(line, refreshAddr, xOffset, ppu0, ppu1);
    }
}

extern "C" void prism_fceumm_on_picture_done(int line, const uint8_t* bgTarget, const uint8_t* sprLineBuf,
                                             int sprXMin, int sprXMax) {
    if (FceummPrismRuntime::s_active) {
        FceummPrismRuntime::s_active->onPictureDone(line, bgTarget, sprLineBuf, sprXMin, sprXMax);
    }
}

BP_PLUGIN_EXPORT uint32_t bp_get_abi_version() {
    return bitprism::kRuntimeAbiVersion;
}

BP_PLUGIN_EXPORT bitprism::IRuntime* bp_create_runtime() {
    return new FceummPrismRuntime();
}

BP_PLUGIN_EXPORT void bp_destroy_runtime(bitprism::IRuntime* runtime) {
    delete runtime;
}
