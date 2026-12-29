#include "bitprism_runtime.h"
#include "cores/ppu_tap/prism_ppu_tap.h"

#include <sfc/sfc.hpp>
#ifdef platform
#undef platform
#endif
#include <heuristics/heuristics.hpp>
#include <heuristics/heuristics.cpp>
#include <heuristics/super-famicom.cpp>
#include <heuristics/game-boy.cpp>
#include <heuristics/bs-memory.cpp>
#include <target-libretro/resources.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <memory>
#include <string>
#include <vector>

namespace {

using namespace nall;

constexpr uint32_t kAudioSampleRate = 44100u;

inline int16_t doubleToPcm16(double v) {
    v *= 32768.0;
    if (v > 32767.0)  return 32767;
    if (v < -32768.0) return -32768;
    return static_cast<int16_t>(std::floor(v + 0.5));
}

std::string deriveSaveKey(const std::string& headerTitle, const char* romPath) {
    // Share exact unified save file name for ALttP (USA/EU/JP/RU Chief-Net)
    // so saves migrate 1:1 between bsnes-hd and Triforge NativeAOT ("Prism-Upgrade").
    std::string upperTitle = headerTitle;
    std::transform(upperTitle.begin(), upperTitle.end(), upperTitle.begin(),
                   [](unsigned char c) { return static_cast<char>(std::toupper(c)); });
    if (upperTitle.find("THE LEGEND OF ZELDA") != std::string::npos ||
        upperTitle.find("ZELDA NO DENSETSU") != std::string::npos) {
        return "snes_zelda_alttp";
    }

    std::string base = romPath ? std::string(romPath) : "snes_game";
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
    return clean.empty() ? "snes_game" : clean;
}

class BsnesHdRuntime final : public bitprism::IRuntime, private Emulator::Platform {
public:
    BsnesHdRuntime() {
        m_tap.allocate();
        m_audioSamples.reserve(2048);
    }

    ~BsnesHdRuntime() override {
        shutdown();
    }

    bitprism::RuntimeInfo getInfo() const override {
        return bitprism::RuntimeInfo{
            "bsnes_hd",
            "bsnes-hd (Prism PPU Z-Tap)",
            "115-hd-prism",
            bitprism::RuntimeType::Emulator,
            bitprism::CAP_WIDESCREEN |
            bitprism::CAP_HD_PACKS |
            bitprism::CAP_LAYERED_RENDER |
            bitprism::CAP_MODS_SUPPORTED |
            bitprism::CAP_MEMORY_ACCESS
        };
    }

    bool init(const bitprism::RuntimeConfig& config, const bitprism::HostCallbacks& callbacks) override {
        m_callbacks        = callbacks;
        m_saveDir          = config.saveDir ? config.saveDir : "";
        m_enableWidescreen = config.enableWidescreen;
        m_dualScreenActive = config.dualScreenActive;

        if (!m_emulator) {
            m_emulator = std::make_unique<SuperFamicom::Interface>();
        }
        Emulator::platform = this;
        Emulator::audio.setFrequency(static_cast<double>(kAudioSampleRate));
        applyCoreConfiguration();

        logMsg(0, "BsnesHdRuntime initialized (widescreen=%d, audio=%u Hz)",
               m_enableWidescreen ? 1 : 0, kAudioSampleRate);
        return true;
    }

    bool loadGame(const uint8_t* romData, size_t romSize, const char* romPath) override {
        if (!m_emulator || !romData || romSize < 0x8000u) {
            logMsg(2, "BsnesHdRuntime::loadGame invalid ROM buffer (%zu bytes)", romSize);
            return false;
        }

        Emulator::platform = this;
        if (m_emulator->loaded()) {
            flushSramToDisk();
            m_emulator->unload();
        }

        // Strip 512-byte SMC copier header if present
        const size_t headerOffset = ((romSize & 0x7FFFu) == 512u) ? 512u : 0u;
        const size_t cleanSize    = romSize - headerOffset;

        nall::vector<uint8_t> rom;
        rom.resize(static_cast<uint>(cleanSize));
        std::memcpy(rom.data(), romData + headerOffset, cleanSize);

        const std::string virtualLoc = (romPath && romPath[0]) ? std::string(romPath) : "cartridge.sfc";
        auto heuristics = Heuristics::SuperFamicom(rom, nall::string(virtualLoc.c_str()));

        m_title    = std::string(heuristics.title().data());
        m_region   = std::string(heuristics.videoRegion().data());
        m_manifest = heuristics.manifest();
        m_isAlttp  = (m_title.find("LEGEND OF ZELDA") != std::string::npos ||
                      m_title.find("Legend of Zelda") != std::string::npos ||
                      m_title.find("ZELDA NO DENSETSU") != std::string::npos);

        m_program.reset();
        m_data.reset();
        m_expansion.reset();

        uint offset = 0;
        if (auto sz = heuristics.programRomSize()) {
            m_program.resize(sz);
            if (offset + sz <= rom.size()) {
                std::memcpy(m_program.data(), rom.data() + offset, sz);
            }
            offset += sz;
        }
        if (auto sz = heuristics.dataRomSize()) {
            m_data.resize(sz);
            if (offset + sz <= rom.size()) {
                std::memcpy(m_data.data(), rom.data() + offset, sz);
            }
            offset += sz;
        }
        if (auto sz = heuristics.expansionRomSize()) {
            m_expansion.resize(sz);
            if (offset + sz <= rom.size()) {
                std::memcpy(m_expansion.data(), rom.data() + offset, sz);
            }
            offset += sz;
        }

        if (!m_saveDir.empty()) {
            std::error_code ec;
            std::filesystem::create_directories(m_saveDir, ec);
            m_savePath = m_saveDir + "/" + deriveSaveKey(m_title, romPath) + ".srm";
        } else {
            m_savePath.clear();
        }

        applyCoreConfiguration();
        if (!m_emulator->load()) {
            logMsg(2, "bsnes-hd SuperFamicom::Interface::load() failed for %s", m_title.c_str());
            return false;
        }

        m_emulator->power();
        m_emulator->connect(SuperFamicom::ID::Port::Controller1, SuperFamicom::ID::Device::Gamepad);
        m_emulator->connect(SuperFamicom::ID::Port::Controller2, SuperFamicom::ID::Device::None);

        m_loaded = true;
        m_frameCounter = 0;
        m_lastFrameW = m_enableWidescreen ? 416u : 256u;
        m_lastFrameH = 224u;
        logMsg(0, "bsnes-hd loaded '%s' (%s), SRAM=%zu bytes, save=%s",
               m_title.c_str(), m_region.c_str(),
               static_cast<size_t>(SuperFamicom::cartridge.ram.size()),
               m_savePath.c_str());
        return true;
    }

    void runFrame(const bitprism::InputState& input) override {
        if (!m_loaded || !m_emulator) return;

        m_input = input;
        m_audioSamples.clear();
        m_gotVideoFrame = false;

        // Clear Z-band buffers before stepping bsnes-hd scanlines
        m_tap.beginFrame(m_lastFrameW, 240u);
        bitprism::ppu::g_activeTap = &m_tap;
        Emulator::platform = this;

        m_emulator->run();

        bitprism::ppu::g_activeTap = nullptr;

        // Build dynamic lighting (ALttP WRAM lantern/dark room hook + ambient day/dungeon)
        std::array<bitprism::PointLight2D, 4> lights{};
        uint32_t lightCount = 0;
        float ambR = 0.88f, ambG = 0.91f, ambB = 0.95f, ambI = 0.92f;

        if (m_isAlttp) {
            const uint8_t* wram = SuperFamicom::cpu.wram;
            const uint8_t gameMode = wram[0x0010];
            const bool indoors = (wram[0x001B] != 0);
            if (gameMode == 0x07u || gameMode == 0x09u) {
                const uint16_t linkX = static_cast<uint16_t>(wram[0x0022] | (wram[0x0023] << 8));
                const uint16_t linkY = static_cast<uint16_t>(wram[0x0020] | (wram[0x0021] << 8));
                const uint16_t bg2X  = static_cast<uint16_t>(wram[0x00E2] | (wram[0x00E3] << 8));
                const uint16_t bg2Y  = static_cast<uint16_t>(wram[0x00E8] | (wram[0x00E9] << 8));
                const float wsOff = (m_tap.canvasWidth > 256u)
                    ? static_cast<float>((m_tap.canvasWidth - 256u) / 2u) : 0.0f;
                const float sx = std::clamp(static_cast<float>((linkX - bg2X) & 0x1FFu) + wsOff + 8.0f,
                                            0.0f, static_cast<float>(m_tap.canvasWidth));
                const float sy = std::clamp(static_cast<float>((linkY - bg2Y) & 0x1FFu) + 8.0f,
                                            0.0f, 224.0f);

                if (indoors) {
                    ambR = 0.56f; ambG = 0.62f; ambB = 0.78f; ambI = 0.68f;
                    lights[lightCount++] = bitprism::PointLight2D{
                        sx, sy, 86.0f, 1.35f, 1.0f, 0.76f, 0.36f, true
                    };
                } else {
                    ambR = 0.94f; ambG = 0.95f; ambB = 0.92f; ambI = 0.96f;
                    lights[lightCount++] = bitprism::PointLight2D{
                        sx, sy, 48.0f, 0.45f, 1.0f, 0.95f, 0.78f, false
                    };
                }
            }
        }

        // Export captured Z-priority layers to Vulkan compositor
        if (m_callbacks.onLayeredFrame) {
            std::array<bitprism::RenderLayer, bitprism::ppu::kBandCount> layers{};
            const uint32_t layerCount = m_tap.exportRenderLayers(layers);

            bitprism::LayeredVideoFrame scene{};
            scene.canvasWidth      = m_tap.canvasWidth;
            scene.canvasHeight     = m_lastFrameH;
            scene.layers           = layers.data();
            scene.layerCount       = layerCount;
            scene.lights           = lightCount ? lights.data() : nullptr;
            scene.lightCount       = lightCount;
            scene.ambientR         = ambR;
            scene.ambientG         = ambG;
            scene.ambientB         = ambB;
            scene.ambientIntensity = ambI;

            m_callbacks.onLayeredFrame(scene, m_callbacks.userData);
        }

        if (m_callbacks.onAudioSamples && !m_audioSamples.empty()) {
            m_callbacks.onAudioSamples(
                m_audioSamples.data(),
                m_audioSamples.size() / 2u,
                kAudioSampleRate,
                m_callbacks.userData
            );
        }

        ++m_frameCounter;
        if ((m_frameCounter % 300u) == 0u) {
            flushSramToDisk();
        }
    }

    void reset() override {
        if (m_loaded && m_emulator) {
            Emulator::platform = this;
            m_emulator->reset();
        }
    }

    void shutdown() override {
        if (m_emulator) {
            if (m_loaded && m_emulator->loaded()) {
                flushSramToDisk();
                m_emulator->unload();
            }
            m_emulator.reset();
        }
        if (Emulator::platform == this) {
            Emulator::platform = nullptr;
        }
        m_loaded = false;
    }

    void setOption(const char* key, const char* value) override {
        if (!key || !value) return;
        const std::string k(key);
        const std::string v(value);
        if (k == "dual_screen_active") {
            m_dualScreenActive = (v == "1" || v == "true");
        } else if (k == "widescreen") {
            m_enableWidescreen = (v == "1" || v == "true");
            if (m_emulator) applyCoreConfiguration();
        }
    }

    void setLayerVisible(uint8_t hardwareIndex, bool visible) override {
        if (hardwareIndex < m_tap.hwLayerVisible.size()) {
            m_tap.hwLayerVisible[hardwareIndex] = visible;
        }
    }

    size_t getMemorySize(bitprism::MemoryDomain domain) const override {
        if (!m_loaded) return 0;
        switch (domain) {
            case bitprism::MemoryDomain::WRAM:  return sizeof(SuperFamicom::cpu.wram);
            case bitprism::MemoryDomain::SRAM:  return static_cast<size_t>(SuperFamicom::cartridge.ram.size());
            case bitprism::MemoryDomain::VRAM:  return 65536u;
            case bitprism::MemoryDomain::CGRAM: return 512u;
            default: return 0;
        }
    }

    size_t readMemory(bitprism::MemoryDomain domain, uint32_t address,
                      uint8_t* outBuffer, size_t size) const override {
        if (!m_loaded || !outBuffer || size == 0) return 0;
        const uint8_t* base = nullptr;
        size_t total = 0;
        switch (domain) {
            case bitprism::MemoryDomain::WRAM:
                base  = SuperFamicom::cpu.wram;
                total = sizeof(SuperFamicom::cpu.wram);
                break;
            case bitprism::MemoryDomain::SRAM:
                base  = SuperFamicom::cartridge.ram.data();
                total = static_cast<size_t>(SuperFamicom::cartridge.ram.size());
                break;
            case bitprism::MemoryDomain::VRAM:
                base  = reinterpret_cast<const uint8_t*>(SuperFamicom::ppufast.vram);
                total = 65536u;
                break;
            case bitprism::MemoryDomain::CGRAM:
                base  = reinterpret_cast<const uint8_t*>(SuperFamicom::ppufast.cgram);
                total = 512u;
                break;
            default:
                return 0;
        }
        if (!base || address >= total) return 0;
        const size_t n = std::min(size, total - address);
        std::memcpy(outBuffer, base + address, n);
        return n;
    }

    size_t writeMemory(bitprism::MemoryDomain domain, uint32_t address,
                       const uint8_t* inBuffer, size_t size) override {
        if (!m_loaded || !inBuffer || size == 0) return 0;
        uint8_t* base = nullptr;
        size_t total = 0;
        switch (domain) {
            case bitprism::MemoryDomain::WRAM:
                base  = SuperFamicom::cpu.wram;
                total = sizeof(SuperFamicom::cpu.wram);
                break;
            case bitprism::MemoryDomain::SRAM:
                base  = SuperFamicom::cartridge.ram.data();
                total = static_cast<size_t>(SuperFamicom::cartridge.ram.size());
                break;
            default:
                return 0;
        }
        if (!base || address >= total) return 0;
        const size_t n = std::min(size, total - address);
        std::memcpy(base + address, inBuffer, n);
        return n;
    }

    size_t getSaveDataSize() const override {
        if (!m_loaded) return 0;
        return static_cast<size_t>(SuperFamicom::cartridge.ram.size());
    }

    bool exportSaveData(uint8_t* outBuffer, size_t maxSize) const override {
        const size_t sz = getSaveDataSize();
        if (!outBuffer || sz == 0 || maxSize < sz) return false;
        std::memcpy(outBuffer, SuperFamicom::cartridge.ram.data(), sz);
        return true;
    }

    bool importSaveData(const uint8_t* inBuffer, size_t size) override {
        const size_t sz = getSaveDataSize();
        if (!inBuffer || sz == 0 || size == 0) return false;
        const size_t copyN = std::min(sz, size);
        std::memcpy(SuperFamicom::cartridge.ram.data(), inBuffer, copyN);
        flushSramToDisk();
        return true;
    }

private:
    void applyCoreConfiguration() {
        if (!m_emulator) return;
        m_emulator->configure("Video/AspectCorrection", false);
        m_emulator->configure("Video/Overscan", true);
        m_emulator->configure("Video/BlurEmulation", false);
        m_emulator->configure("Video/ColorEmulation", false);
        m_emulator->configure("Video/Saturation", 100);
        m_emulator->configure("Video/Gamma", 100);
        m_emulator->configure("Video/Luminance", 100);

        m_emulator->configure("Hacks/Hotfixes", true);
        m_emulator->configure("Hacks/Entropy", "None");
        m_emulator->configure("Hacks/PPU/Fast", true);
        m_emulator->configure("Hacks/PPU/Deinterlace", true);
        m_emulator->configure("Hacks/PPU/NoSpriteLimit", true);
        m_emulator->configure("Hacks/DSP/Fast", true);

        // Mode7/Scale = 1 enables HD widescreen pipeline at crisp 1x native pixel resolution
        m_emulator->configure("Hacks/PPU/Mode7/Scale", 1);
        m_emulator->configure("Hacks/PPU/Mode7/Perspective", 1);
        m_emulator->configure("Hacks/PPU/Mode7/Supersample", 1);
        m_emulator->configure("Hacks/PPU/Mode7/Mosaic", 1);
        m_emulator->configure("Hacks/PPU/Mode7/WsMode", m_enableWidescreen ? 2 : 0);
        // Widescreen = 80 -> wsExt = 80 -> 256 + 160 = 416x224 (~16:9, <= 512 kMaxCanvasW)
        m_emulator->configure("Hacks/PPU/Mode7/Widescreen", m_enableWidescreen ? 80 : 0);
        // Safe auto horizontal+vertical widescreen for BG1/2, keep BG3 HUD centered/clean
        m_emulator->configure("Hacks/PPU/Mode7/Wsbg1", 16);
        m_emulator->configure("Hacks/PPU/Mode7/Wsbg2", 16);
        m_emulator->configure("Hacks/PPU/Mode7/Wsbg3", 0);
        m_emulator->configure("Hacks/PPU/Mode7/Wsbg4", 16);
        m_emulator->configure("Hacks/PPU/Mode7/Wsobj", 0);
        m_emulator->configure("Hacks/PPU/Mode7/Igwin", 1);
        m_emulator->configure("Hacks/PPU/Mode7/Igwinx", 128);
        m_emulator->configure("Hacks/PPU/Mode7/WsBgCol", 1);
        m_emulator->configure("Hacks/PPU/Mode7/WsMarker", 0);
    }

    void flushSramToDisk() const {
        if (m_savePath.empty()) return;
        const size_t sz = static_cast<size_t>(SuperFamicom::cartridge.ram.size());
        if (sz == 0) return;
        std::ofstream ofs(m_savePath, std::ios::binary | std::ios::trunc);
        if (ofs) {
            ofs.write(reinterpret_cast<const char*>(SuperFamicom::cartridge.ram.data()),
                      static_cast<std::streamsize>(sz));
        }
    }

    // --- Emulator::Platform virtuals ---
    auto open(uint id, nall::string name, vfs::file::mode mode, bool /*required*/)
        -> shared_pointer<vfs::file> override {
        if (name == "ipl.rom" && mode == vfs::file::mode::read) {
            return vfs::memory::file::open(iplrom, sizeof(iplrom));
        }
        if (name == "boards.bml" && mode == vfs::file::mode::read) {
            return vfs::memory::file::open(Boards, sizeof(Boards));
        }
        if (id == SuperFamicom::ID::SuperFamicom) {
            if (name == "manifest.bml" && mode == vfs::file::mode::read) {
                return vfs::memory::file::open(m_manifest.data<uint8_t>(), m_manifest.size());
            }
            if (name == "program.rom" && mode == vfs::file::mode::read) {
                return vfs::memory::file::open(m_program.data(), m_program.size());
            }
            if (name == "data.rom" && mode == vfs::file::mode::read && m_data.size() > 0) {
                return vfs::memory::file::open(m_data.data(), m_data.size());
            }
            if (name == "expansion.rom" && mode == vfs::file::mode::read && m_expansion.size() > 0) {
                return vfs::memory::file::open(m_expansion.data(), m_expansion.size());
            }
            if (name == "save.ram" && !m_savePath.empty()) {
                return vfs::fs::file::open(nall::string(m_savePath.c_str()), mode);
            }
        }
        return {};
    }

    auto load(uint id, nall::string /*name*/, nall::string /*type*/, nall::vector<nall::string> options)
        -> Emulator::Platform::Load override {
        if (id == SuperFamicom::ID::SuperFamicom) {
            return {id, nall::string(m_region.c_str())};
        }
        return {id, options ? options[0] : nall::string("")};
    }

    auto videoFrame(const uint32* data, uint pitch, uint width, uint height, uint /*scale*/) -> void override {
        m_gotVideoFrame = true;
        if (width > 0 && width <= bitprism::ppu::kMaxCanvasW) {
            m_lastFrameW = width;
        }
        const uint32_t visH = (height >= 240u) ? 224u : std::min<uint32_t>(height, 240u);
        m_lastFrameH = visH;

        // Fallback safety: if forcedBlank or rare PPU mode produced no WorldLow band,
        // populate WorldLow directly from bsnes-hd's XRGB8888 framebuffer so screen is never blank.
        auto& world = m_tap.bands[static_cast<size_t>(bitprism::ppu::PrismBand::WorldLow)];
        if (!world.active && data && width > 0 && height > 0) {
            const uint32_t copyW = std::min<uint32_t>(width, bitprism::ppu::kMaxCanvasW);
            const uint32_t copyH = std::min<uint32_t>(visH, bitprism::ppu::kMaxCanvasH);
            m_tap.canvasWidth  = copyW;
            m_tap.canvasHeight = copyH;
            const uint32_t stridePx = pitch / sizeof(uint32_t);
            const uint32_t yOff = (height >= 240u) ? 8u : 0u;
            for (uint32_t y = 0; y < copyH; ++y) {
                const uint32_t* srcRow = data + (y + yOff) * stridePx;
                for (uint32_t x = 0; x < copyW; ++x) {
                    const uint32_t c = srcRow[x];
                    const uint32_t rgba = bitprism::ppu::packRgba8888(
                        static_cast<uint8_t>((c >> 16) & 0xFFu),
                        static_cast<uint8_t>((c >>  8) & 0xFFu),
                        static_cast<uint8_t>((c >>  0) & 0xFFu),
                        255u);
                    m_tap.writeBandPixel(bitprism::ppu::PrismBand::WorldLow, x, y, rgba, 0u);
                }
            }
        }
    }

    auto audioFrame(const double* samples, uint channels) -> void override {
        if (!samples || channels == 0) return;
        const int16_t l = doubleToPcm16(samples[0]);
        const int16_t r = doubleToPcm16(channels > 1 ? samples[1] : samples[0]);
        m_audioSamples.push_back(l);
        m_audioSamples.push_back(r);
    }

    auto inputPoll(uint port, uint device, uint input) -> int16 override {
        if (port != SuperFamicom::ID::Port::Controller1 ||
            device != SuperFamicom::ID::Device::Gamepad) {
            return 0;
        }
        const uint32_t b = m_input.buttons;
        constexpr int16_t kDeadzone = 10000;
        switch (input) {
            case SuperFamicom::Gamepad::Up:     return ((b & bitprism::BTN_UP)    || m_input.leftStickY < -kDeadzone) ? 1 : 0;
            case SuperFamicom::Gamepad::Down:   return ((b & bitprism::BTN_DOWN)  || m_input.leftStickY >  kDeadzone) ? 1 : 0;
            case SuperFamicom::Gamepad::Left:   return ((b & bitprism::BTN_LEFT)  || m_input.leftStickX < -kDeadzone) ? 1 : 0;
            case SuperFamicom::Gamepad::Right:  return ((b & bitprism::BTN_RIGHT) || m_input.leftStickX >  kDeadzone) ? 1 : 0;
            case SuperFamicom::Gamepad::B:      return (b & bitprism::BTN_B)      ? 1 : 0;
            case SuperFamicom::Gamepad::A:      return (b & bitprism::BTN_A)      ? 1 : 0;
            case SuperFamicom::Gamepad::Y:      return (b & bitprism::BTN_Y)      ? 1 : 0;
            case SuperFamicom::Gamepad::X:      return (b & bitprism::BTN_X)      ? 1 : 0;
            case SuperFamicom::Gamepad::L:      return (b & bitprism::BTN_L)      ? 1 : 0;
            case SuperFamicom::Gamepad::R:      return (b & bitprism::BTN_R)      ? 1 : 0;
            case SuperFamicom::Gamepad::Select: return (b & bitprism::BTN_SELECT) ? 1 : 0;
            case SuperFamicom::Gamepad::Start:  return (b & bitprism::BTN_START)  ? 1 : 0;
            default: return 0;
        }
    }

    template <typename... Args>
    void logMsg(int level, const char* fmt, Args... args) {
        if (!m_callbacks.onLog || !fmt) return;
        if constexpr (sizeof...(Args) == 0) {
            m_callbacks.onLog(level, fmt, m_callbacks.userData);
        } else {
            char buf[512];
            std::snprintf(buf, sizeof(buf), fmt, args...);
            m_callbacks.onLog(level, buf, m_callbacks.userData);
        }
    }

    std::unique_ptr<SuperFamicom::Interface> m_emulator;
    bitprism::HostCallbacks m_callbacks{};
    bitprism::ppu::PrismPpuTap m_tap;

    std::string m_saveDir;
    std::string m_savePath;
    std::string m_title;
    std::string m_region = "NTSC";
    nall::string m_manifest;
    nall::vector<uint8_t> m_program;
    nall::vector<uint8_t> m_data;
    nall::vector<uint8_t> m_expansion;

    std::vector<int16_t> m_audioSamples;
    bitprism::InputState m_input{};

    bool     m_enableWidescreen = true;
    bool     m_dualScreenActive = false;
    bool     m_loaded           = false;
    bool     m_isAlttp          = false;
    bool     m_gotVideoFrame    = false;
    uint32_t m_lastFrameW       = 416u;
    uint32_t m_lastFrameH       = 224u;
    uint64_t m_frameCounter     = 0;
};

} // namespace

BP_PLUGIN_EXPORT uint32_t bp_get_abi_version() {
    return bitprism::kRuntimeAbiVersion;
}

BP_PLUGIN_EXPORT bitprism::IRuntime* bp_create_runtime() {
    return new BsnesHdRuntime();
}

BP_PLUGIN_EXPORT void bp_destroy_runtime(bitprism::IRuntime* instance) {
    delete instance;
}
