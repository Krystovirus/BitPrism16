#include "bitprism_runtime.h"
#include "cores/ppu_tap/prism_ppu_tap.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <string>
#include <vector>

namespace {

using namespace bitprism;
using namespace bitprism::ppu;

constexpr uint32_t kWidth  = 426;
constexpr uint32_t kHeight = 240;
constexpr uint32_t kAudioSampleRate = 32040;
constexpr uint32_t kAudioFramesPerTick = 534; // 32040 / 60

class TestPrismRuntime final : public IRuntime {
public:
    RuntimeInfo getInfo() const override {
        return RuntimeInfo{
            "test_prism_sandbox",
            "BitPrism16 Hyrule Bridge UHD Sandbox",
            "0.1.0-mvp1",
            RuntimeType::NativePort,
            CAP_WIDESCREEN | CAP_HD_PACKS | CAP_LAYERED_RENDER |
            CAP_PBR_TILE_STREAM | CAP_MODS_SUPPORTED | CAP_MEMORY_ACCESS
        };
    }

    bool init(const RuntimeConfig& config, const HostCallbacks& callbacks) override {
        m_callbacks = callbacks;
        m_dualScreenActive = config.dualScreenActive;
        m_tap.allocate();

        // Populate material lookup table (0..2047)
        m_tap.tileMaterialLut.fill(static_cast<uint8_t>(MaterialTag::Default));
        m_tap.tileMaterialLut[1] = static_cast<uint8_t>(MaterialTag::WaterReflective);
        m_tap.tileMaterialLut[2] = static_cast<uint8_t>(MaterialTag::SolidOccluder);
        m_tap.tileMaterialLut[3] = static_cast<uint8_t>(MaterialTag::EmissiveLight);
        m_tap.tileMaterialLut[4] = static_cast<uint8_t>(MaterialTag::FoliageWind);
        m_tap.tileMaterialLut[5] = static_cast<uint8_t>(MaterialTag::Metallic);

        // Initialize ALttP-compatible WRAM (64 KB) + SRAM (8 KB)
        m_wram.assign(65536, 0u);
        m_sram.assign(8192, 0u);
        initWramDefaults();

        m_audioBuf.resize(kAudioFramesPerTick * 2, 0);
        m_initialized = true;
        return true;
    }

    bool loadGame(const uint8_t* romData, size_t romSize, const char* romPath) override {
        (void)romData;
        (void)romSize;
        (void)romPath;
        m_frameCount = 0;
        m_playerX = 212.0f;
        m_playerY = 122.0f;
        syncPlayerToWram();
        m_loaded = true;
        return true;
    }

    void runFrame(const InputState& input) override {
        if (!m_initialized) return;
        ++m_frameCount;

        // 1. Update hero movement (manual D-Pad/stick or gentle figure-8 patrol passing under canopy!)
        float dx = 0.0f;
        float dy = 0.0f;
        if (input.buttons & BTN_LEFT)  dx -= 1.6f;
        if (input.buttons & BTN_RIGHT) dx += 1.6f;
        if (input.buttons & BTN_UP)    dy -= 1.6f;
        if (input.buttons & BTN_DOWN)  dy += 1.6f;
        if (std::abs(input.leftStickX) > 4000) dx += (input.leftStickX / 32767.0f) * 1.8f;
        if (std::abs(input.leftStickY) > 4000) dy += (input.leftStickY / 32767.0f) * 1.8f;

        if (dx != 0.0f || dy != 0.0f) {
            m_manualControlFrames = 180;
            m_playerX = std::clamp(m_playerX + dx, 48.0f, static_cast<float>(kWidth - 48));
            m_playerY = std::clamp(m_playerY + dy, 48.0f, static_cast<float>(kHeight - 36));
        } else if (m_manualControlFrames > 0) {
            --m_manualControlFrames;
        } else {
            const float t = static_cast<float>(m_frameCount) * 0.022f;
            m_playerX = 213.0f + std::sin(t) * 66.0f;
            m_playerY = 114.0f + std::sin(t * 2.0f) * 24.0f;
        }
        syncPlayerToWram();

        // 2. Render Z-priority resolved scene via PrismPpuTap
        m_tap.beginFrame(kWidth, kHeight);
        m_tap.setColorMathBlendMode(LayerBlendMode::Additive);

        const float scrollX = std::sin(static_cast<float>(m_frameCount) * 0.008f) * 14.0f;
        m_tap.bands[static_cast<size_t>(PrismBand::WorldLow)].scrollX = scrollX;

        renderWorldLow();
        renderSprites();
        renderCanopyHigh();
        renderColorMathLantern();
        renderHud();

        // 3. Emit LayeredVideoFrame to Vulkan compositor
        if (m_callbacks.onLayeredFrame) {
            std::array<RenderLayer, kBandCount> layers{};
            const uint32_t layerCount = m_tap.exportRenderLayers(layers);

            const float flicker = 0.88f + 0.12f * std::sin(static_cast<float>(m_frameCount) * 0.23f);
            std::array<PointLight2D, 3> lights = {{
                {154.0f, 94.0f,  118.0f, 1.35f * flicker, 1.0f, 0.62f, 0.24f, true},
                {272.0f, 94.0f,  118.0f, 1.35f * flicker, 1.0f, 0.62f, 0.24f, true},
                {m_playerX, m_playerY, 92.0f, 1.15f, 0.48f, 0.84f, 1.0f, true}
            }};

            LayeredVideoFrame scene{};
            scene.canvasWidth      = kWidth;
            scene.canvasHeight     = kHeight;
            scene.layers           = layers.data();
            scene.layerCount       = layerCount;
            scene.lights           = lights.data();
            scene.lightCount       = static_cast<uint32_t>(lights.size());
            scene.ambientR         = 0.22f;
            scene.ambientG         = 0.28f;
            scene.ambientB         = 0.40f;
            scene.ambientIntensity = 0.72f;

            m_callbacks.onLayeredFrame(scene, m_callbacks.userData);
        }

        // 4. Emit gentle retro synth triad stereo PCM (32040 Hz -> AAudio resampler test)
        if (m_callbacks.onAudioSamples && m_audioEnabled) {
            constexpr float kTwoPi = 6.28318530718f;
            const float notes[4] = {220.0f, 261.63f, 329.63f, 392.0f};
            const float freq = notes[(m_frameCount / 90) % 4];
            for (uint32_t i = 0; i < kAudioFramesPerTick; ++i) {
                m_phase += (kTwoPi * freq) / static_cast<float>(kAudioSampleRate);
                if (m_phase > kTwoPi) m_phase -= kTwoPi;
                const float tri = (2.0f / 3.14159265f) * std::asin(std::sin(m_phase));
                const int16_t s = static_cast<int16_t>(tri * 1400.0f);
                m_audioBuf[i * 2]     = s;
                m_audioBuf[i * 2 + 1] = s;
            }
            m_callbacks.onAudioSamples(m_audioBuf.data(), kAudioFramesPerTick, kAudioSampleRate, m_callbacks.userData);
        }
    }

    void reset() override {
        m_frameCount = 0;
        initWramDefaults();
    }

    void shutdown() override {
        m_initialized = false;
        m_loaded = false;
    }

    void setOption(const char* key, const char* value) override {
        if (!key || !value) return;
        const std::string k(key);
        const std::string v(value);
        if (k == "dual_screen_active") {
            m_dualScreenActive = (v == "1" || v == "true");
        } else if (k == "audio_enabled") {
            m_audioEnabled = (v == "1" || v == "true");
        }
    }

    void setLayerVisible(uint8_t hardwareIndex, bool visible) override {
        if (hardwareIndex < m_tap.hwLayerVisible.size()) {
            m_tap.hwLayerVisible[hardwareIndex] = visible;
        }
    }

    size_t getMemorySize(MemoryDomain domain) const override {
        if (domain == MemoryDomain::WRAM) return m_wram.size();
        if (domain == MemoryDomain::SRAM) return m_sram.size();
        return 0;
    }

    size_t readMemory(MemoryDomain domain, uint32_t address,
                      uint8_t* outBuffer, size_t size) const override {
        if (!outBuffer || size == 0) return 0;
        const auto* mem = (domain == MemoryDomain::WRAM) ? &m_wram
                        : (domain == MemoryDomain::SRAM) ? &m_sram : nullptr;
        if (!mem || address >= mem->size()) return 0;
        const size_t n = std::min(size, mem->size() - address);
        std::memcpy(outBuffer, mem->data() + address, n);
        return n;
    }

    size_t writeMemory(MemoryDomain domain, uint32_t address,
                       const uint8_t* inBuffer, size_t size) override {
        if (!inBuffer || size == 0) return 0;
        auto* mem = (domain == MemoryDomain::WRAM) ? &m_wram
                  : (domain == MemoryDomain::SRAM) ? &m_sram : nullptr;
        if (!mem || address >= mem->size()) return 0;
        const size_t n = std::min(size, mem->size() - address);
        std::memcpy(mem->data() + address, inBuffer, n);
        return n;
    }

    size_t getSaveDataSize() const override { return m_sram.size(); }

    bool exportSaveData(uint8_t* outBuffer, size_t maxSize) const override {
        if (!outBuffer || maxSize < m_sram.size()) return false;
        std::memcpy(outBuffer, m_sram.data(), m_sram.size());
        return true;
    }

    bool importSaveData(const uint8_t* inBuffer, size_t size) override {
        if (!inBuffer || size == 0 || size > m_sram.size()) return false;
        std::memcpy(m_sram.data(), inBuffer, size);
        return true;
    }

private:
    void initWramDefaults() {
        std::fill(m_wram.begin(), m_wram.end(), 0u);
        m_wram[0x0010] = 9u;   // game_mode = Overworld (safe_write_guard allows 7 or 9)
        m_wram[0x008A] = 0x2Bu;
        m_wram[0x0202] = 3u;   // equipped_item = Hookshot
        // Rupees = 482 (u16_le)
        m_wram[0xF360] = static_cast<uint8_t>(482 & 0xFF);
        m_wram[0xF361] = static_cast<uint8_t>((482 >> 8) & 0xFF);
        m_wram[0xF36C] = 128u; // hp_max (16 hearts * 8)
        m_wram[0xF36D] = 116u; // hp_current (14.5 hearts)
        m_wram[0xF36E] = 96u;  // magic (96/128)
        // Owned inventory items
        m_wram[0xF340] = 1u; // Bow
        m_wram[0xF341] = 1u; // Boomerang
        m_wram[0xF342] = 1u; // Hookshot
        m_wram[0xF343] = 10u; // Bombs
        m_wram[0xF345] = 1u; // Fire Rod
        m_wram[0xF34A] = 1u; // Lantern
    }

    void syncPlayerToWram() {
        const uint16_t px = static_cast<uint16_t>(std::clamp(m_playerX * 9.0f, 0.0f, 4095.0f));
        const uint16_t py = static_cast<uint16_t>(std::clamp(m_playerY * 16.0f, 0.0f, 4095.0f));
        m_wram[0x0020] = static_cast<uint8_t>(py & 0xFF);
        m_wram[0x0021] = static_cast<uint8_t>((py >> 8) & 0xFF);
        m_wram[0x0022] = static_cast<uint8_t>(px & 0xFF);
        m_wram[0x0023] = static_cast<uint8_t>((px >> 8) & 0xFF);
    }

    void renderWorldLow() {
        for (uint32_t y = 0; y < kHeight; ++y) {
            for (uint32_t x = 0; x < kWidth; ++x) {
                uint16_t tileId = 0; // Grass / stone
                uint32_t col = 0;

                const bool isRiver = (y >= 132 && y < 194);
                const bool isBridge = (x >= 170 && x < 256 && y >= 122 && y < 204);
                const bool isWall = (y >= 30 && y < 74 && (x < 186 || x >= 240));
                const bool isArchGap = (y >= 30 && y < 74 && x >= 186 && x < 240);

                if (isWall) {
                    tileId = 2; // SolidOccluder
                    const bool mortar = ((x % 16) == 0 || (y % 12) == 0);
                    col = mortar ? packRgba8888(46, 52, 66) : packRgba8888(110, 122, 140);
                } else if (isArchGap) {
                    col = packRgba8888(14, 18, 28);
                } else if (isBridge) {
                    const bool mortar = ((x % 16) == 0 || (y % 10) == 0);
                    const bool rail = (x < 176 || x >= 250);
                    tileId = rail ? 5 : 0; // Metallic studs on bridge edges
                    col = rail ? packRgba8888(134, 148, 168)
                               : (mortar ? packRgba8888(58, 66, 80) : packRgba8888(146, 152, 162));
                } else if (isRiver) {
                    tileId = 1; // WaterReflective
                    const uint8_t shade = static_cast<uint8_t>(110 + ((x + y) % 16));
                    col = packRgba8888(26, static_cast<uint8_t>(shade - 10), 176);
                } else {
                    const bool tuft = (((x / 8) + (y / 8)) % 2 == 0) && ((x % 8) == 3 && (y % 8) == 4);
                    col = tuft ? packRgba8888(78, 158, 88) : packRgba8888(44, 114, 62);
                }

                // Write via SNES Mode 1 BG1 priority=0 -> PrismBand::WorldLow
                m_tap.writeSnesPixel(0, 0, false, x, y, col, tileId);
            }
        }

        // Two glowing torches (tileId=3 -> MaterialTag::EmissiveLight)
        const int tx[2] = {154, 272};
        for (int i = 0; i < 2; ++i) {
            for (int dy = -6; dy <= 6; ++dy) {
                for (int dx = -5; dx <= 5; ++dx) {
                    const int px = tx[i] + dx;
                    const int py = 94 + dy;
                    if (dx * dx + dy * dy <= 25) {
                        const uint32_t c = (dx * dx + dy * dy <= 8)
                            ? packRgba8888(255, 240, 150)
                            : packRgba8888(255, 130, 32);
                        m_tap.writeSnesPixel(0, 0, false, static_cast<uint32_t>(px), static_cast<uint32_t>(py), c, 3);
                    }
                }
            }
        }
    }

    void renderSprites() {
        const int cx = static_cast<int>(m_playerX);
        const int cy = static_cast<int>(m_playerY);
        for (int dy = -12; dy <= 12; ++dy) {
            for (int dx = -9; dx <= 9; ++dx) {
                const int px = cx + dx;
                const int py = cy + dy;
                if (px < 0 || py < 0 || px >= static_cast<int>(kWidth) || py >= static_cast<int>(kHeight)) continue;
                uint32_t c = 0;
                if (dy <= -5 && std::abs(dx) <= 6) {
                    c = packRgba8888(34, 158, 68); // Cap
                } else if (dy > -5 && dy <= -1 && std::abs(dx) <= 5) {
                    c = packRgba8888(248, 208, 156); // Face
                } else if (dy > -1 && dy <= 9 && std::abs(dx) <= 7) {
                    c = (dx < -4) ? packRgba8888(56, 128, 238) // Shield
                                  : packRgba8888(46, 194, 88); // Tunic
                } else if (dx >= 7 && dx <= 9 && dy >= -10 && dy <= 6) {
                    c = packRgba8888(226, 240, 255); // Sword blade
                }
                if (c != 0) {
                    // SNES OBJ priority=2 -> PrismBand::MainSprites
                    m_tap.writeSnesPixel(4, 2, false, static_cast<uint32_t>(px), static_cast<uint32_t>(py), c, 0);
                }
            }
        }
    }

    void renderCanopyHigh() {
        // High-priority tree canopy & stone archway (SNES BG1 tilePriority=1 -> PrismBand::CanopyHigh)
        // Proves Link walks UNDER foliage/archways instead of clipping on top of them!
        const int canopies[2][2] = {{148, 114}, {278, 114}};
        for (int i = 0; i < 2; ++i) {
            for (int dy = -20; dy <= 20; ++dy) {
                for (int dx = -22; dx <= 22; ++dx) {
                    const int d2 = dx * dx + dy * dy;
                    if (d2 <= 380) {
                        const int px = canopies[i][0] + dx;
                        const int py = canopies[i][1] + dy;
                        const uint32_t c = (d2 < 160) ? packRgba8888(58, 170, 86, 255)
                                                      : packRgba8888(26, 104, 52, 255);
                        m_tap.writeSnesPixel(0, 1, false, static_cast<uint32_t>(px), static_cast<uint32_t>(py), c, 4);
                    }
                }
            }
        }
    }

    void renderColorMathLantern() {
        // Subtle additive warm subscreen glow around player (SNES Color Math layer)
        const int cx = static_cast<int>(m_playerX);
        const int cy = static_cast<int>(m_playerY);
        for (int dy = -26; dy <= 26; ++dy) {
            for (int dx = -26; dx <= 26; ++dx) {
                const int d2 = dx * dx + dy * dy;
                if (d2 >= 676) continue;
                const int px = cx + dx;
                const int py = cy + dy;
                if (px < 0 || py < 0 || px >= static_cast<int>(kWidth) || py >= static_cast<int>(kHeight)) continue;
                const float falloff = 1.0f - std::sqrt(static_cast<float>(d2)) / 26.0f;
                const uint8_t a = static_cast<uint8_t>(falloff * 78.0f);
                m_tap.writeSnesPixel(1, 0, true, static_cast<uint32_t>(px), static_cast<uint32_t>(py),
                                     packRgba8888(90, 195, 255, a), 0);
            }
        }
    }

    void renderHud() {
        // SNES BG3 priority=1 top-left hearts HUD (automatically hidden by Vulkan when dualScreenActive!)
        for (int h = 0; h < 8; ++h) {
            const uint32_t bx = 18 + static_cast<uint32_t>(h * 12);
            for (uint32_t dy = 0; dy < 8; ++dy) {
                for (uint32_t dx = 0; dx < 9; ++dx) {
                    if ((dy == 0 && (dx == 0 || dx == 4 || dx == 8)) ||
                        (dy >= 5 && (dx < dy - 4 || dx > 12 - dy))) {
                        continue;
                    }
                    m_tap.writeSnesPixel(2, 1, false, bx + dx, 12 + dy, packRgba8888(236, 56, 78, 255), 0);
                }
            }
        }
    }

    HostCallbacks m_callbacks{};
    PrismPpuTap m_tap{};
    std::vector<uint8_t> m_wram;
    std::vector<uint8_t> m_sram;
    std::vector<int16_t> m_audioBuf;
    uint64_t m_frameCount = 0;
    float m_playerX = 212.0f;
    float m_playerY = 122.0f;
    int m_manualControlFrames = 0;
    float m_phase = 0.0f;
    bool m_dualScreenActive = false;
    bool m_audioEnabled = true;
    bool m_initialized = false;
    bool m_loaded = false;
};

} // namespace

BP_PLUGIN_EXPORT uint32_t bp_get_abi_version() {
    return bitprism::kRuntimeAbiVersion;
}

BP_PLUGIN_EXPORT bitprism::IRuntime* bp_create_runtime() {
    return new TestPrismRuntime();
}

BP_PLUGIN_EXPORT void bp_destroy_runtime(bitprism::IRuntime* instance) {
    delete instance;
}
