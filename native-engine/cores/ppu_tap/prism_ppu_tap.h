#pragma once

#include "bitprism_runtime.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <vector>

namespace bitprism::ppu {

constexpr uint32_t kMaxCanvasW = 512; // Room for 16:9 / 21:9 widescreen (e.g. 426x240)
constexpr uint32_t kMaxCanvasH = 240;

// Semantic Z-priority bands (FIX #1: prevents raw BG1..BG4 splitting from placing
// sprites above BG1/BG2 priority-1 tree canopies or breaking SNES Subscreen Color Math).
enum class PrismBand : uint8_t {
    BackdropFar        = 0, // BG3 prio 0 / BG4 / far parallax (zOrder 0)
    WorldLow           = 1, // BG1/BG2 prio 0: floors, walls, water, lava -> G-Buffer (zOrder 10)
    MainSprites        = 2, // OBJ prio 0..2: player, enemies, items -> SSR & bevel (zOrder 20)
    CanopyHigh         = 3, // BG1/BG2 prio 1 + OBJ prio 3: canopies/arches ABOVE player (zOrder 30)
    ColorMathSubscreen = 4, // SNES CGWSEL/CGADSUB lantern cone, Lost Woods fog, windows (zOrder 40)
    HudOverlay         = 5, // BG3 prio 1 HUD -> hidden automatically when dualScreenActive (zOrder 100)
    Count              = 6
};

constexpr size_t kBandCount = static_cast<size_t>(PrismBand::Count);

struct CapturedBandBuffer {
    LayerKind kind = LayerKind::BackgroundMain;
    LayerBlendMode blendMode = LayerBlendMode::Alpha;
    uint8_t hardwareHint = 0;
    int16_t zOrder = 10;

    std::vector<uint32_t> rgba;       // RGBA8888 (ABGR little-endian in uint32_t: R in LSB)
    std::vector<uint8_t>  materials;  // Per-pixel MaterialTag
    std::vector<TileInstance> tiles;  // Tile hash stream for UHD PBR instancing
    float scrollX = 0.0f;
    float scrollY = 0.0f;
    bool  active  = false;
};

// Resolves SNES Mode 1 pixel/tile hardware priority into semantic PrismBand.
// In SNES Mode 1 (ALttP, SMW, Super Metroid, Chrono Trigger):
//   BG3 prio 1 (when BGMODE bit 3 = 1) > OBJ prio 3 > BG1/2 prio 1 > OBJ prio 2 > BG1/2 prio 0 > OBJ prio 0..1 > BG3 prio 0.
inline PrismBand resolveSnesMode1Band(uint8_t hwLayer,
                                      uint8_t tilePriority,
                                      bool bg3HighPriorityHud,
                                      bool isSubscreenColorMath) {
    if (isSubscreenColorMath) {
        return PrismBand::ColorMathSubscreen;
    }
    if (hwLayer == 2u && tilePriority != 0u && bg3HighPriorityHud) {
        return PrismBand::HudOverlay;
    }
    if (hwLayer == 4u) { // OBJ (Sprites)
        return (tilePriority >= 3u) ? PrismBand::CanopyHigh : PrismBand::MainSprites;
    }
    if ((hwLayer == 0u || hwLayer == 1u) && tilePriority != 0u) {
        return PrismBand::CanopyHigh; // Tree canopies, doorway arches, bridges above Link!
    }
    if (hwLayer == 0u || hwLayer == 1u) {
        return PrismBand::WorldLow;
    }
    return PrismBand::BackdropFar;
}

inline uint32_t packRgba8888(uint8_t r, uint8_t g, uint8_t b, uint8_t a = 255u) {
    return static_cast<uint32_t>(r) |
           (static_cast<uint32_t>(g) << 8) |
           (static_cast<uint32_t>(b) << 16) |
           (static_cast<uint32_t>(a) << 24);
}

class PrismPpuTap {
public:
    uint32_t canvasWidth  = 426;
    uint32_t canvasHeight = 240;

    std::array<CapturedBandBuffer, kBandCount> bands{};

    // O(1) scanline lookup table from VRAM tile index (0..2047) -> MaterialTag
    std::array<uint8_t, 2048> tileMaterialLut{};
    std::array<uint64_t, 2048> vramTileHashes{};
    std::array<uint8_t, 2048> vramTileDirty{};

    bool bg3HighPriorityHud = true;
    std::array<bool, 6> hwLayerVisible{true, true, true, true, true, true};

    void allocate() {
        const std::array<LayerKind, kBandCount> kinds = {
            LayerKind::BackgroundFar,
            LayerKind::BackgroundMain,
            LayerKind::Sprites,
            LayerKind::Foreground,
            LayerKind::Effect,
            LayerKind::Hud
        };
        const std::array<int16_t, kBandCount> zOrders = {0, 10, 20, 30, 40, 100};
        const std::array<uint8_t, kBandCount> hwHints = {3, 0, 4, 1, 5, 2};

        for (size_t i = 0; i < kBandCount; ++i) {
            auto& b = bands[i];
            b.kind = kinds[i];
            b.blendMode = LayerBlendMode::Alpha;
            b.zOrder = zOrders[i];
            b.hardwareHint = hwHints[i];
            b.rgba.assign(static_cast<size_t>(kMaxCanvasW) * kMaxCanvasH, 0u);
            b.materials.assign(static_cast<size_t>(kMaxCanvasW) * kMaxCanvasH, 0u);
            b.tiles.reserve(2048);
            b.active = false;
        }
        vramTileDirty.fill(1u);
    }

    void beginFrame(uint32_t w, uint32_t h) {
        canvasWidth  = std::min(w, kMaxCanvasW);
        canvasHeight = std::min(h, kMaxCanvasH);

        const size_t pxCount = static_cast<size_t>(canvasWidth) * canvasHeight;
        for (auto& b : bands) {
            std::fill_n(b.rgba.data(), pxCount, 0u);
            std::fill_n(b.materials.data(), pxCount, 0u);
            b.tiles.clear();
            b.active = false;
        }
        bands[static_cast<size_t>(PrismBand::ColorMathSubscreen)].blendMode = LayerBlendMode::Additive;
    }

    void setColorMathBlendMode(LayerBlendMode mode) {
        bands[static_cast<size_t>(PrismBand::ColorMathSubscreen)].blendMode = mode;
    }

    inline void writeBandPixel(PrismBand band, uint32_t x, uint32_t y,
                               uint32_t rgba8888, uint8_t materialTag = 0u) {
        if (x >= canvasWidth || y >= canvasHeight) return;
        auto& dst = bands[static_cast<size_t>(band)];
        dst.active = true;
        const size_t idx = static_cast<size_t>(y) * canvasWidth + x;
        dst.rgba[idx] = rgba8888;
        dst.materials[idx] = materialTag;
    }

    inline void writeSnesPixel(uint8_t hwLayer, uint8_t tilePriority, bool isSubscreenColorMath,
                               uint32_t x, uint32_t y, uint32_t rgba8888, uint16_t vramTileId) {
        if (hwLayer < hwLayerVisible.size() && !hwLayerVisible[hwLayer]) return;
        const PrismBand band = resolveSnesMode1Band(hwLayer, tilePriority, bg3HighPriorityHud, isSubscreenColorMath);
        const uint8_t matTag = tileMaterialLut[vramTileId & 0x7FFu];
        writeBandPixel(band, x, y, rgba8888, matTag);
    }

    inline void recordSnesTile(uint8_t hwLayer, uint8_t tilePriority, bool isSubscreenColorMath,
                               uint16_t vramTileId, uint16_t paletteIdx,
                               float screenX, float screenY, float sizePx, uint8_t flipFlags) {
        if (hwLayer < hwLayerVisible.size() && !hwLayerVisible[hwLayer]) return;
        const PrismBand band = resolveSnesMode1Band(hwLayer, tilePriority, bg3HighPriorityHud, isSubscreenColorMath);
        auto& dst = bands[static_cast<size_t>(band)];
        const uint16_t safeId = vramTileId & 0x7FFu;
        TileInstance inst{};
        inst.tileHash     = vramTileHashes[safeId] ^ (static_cast<uint64_t>(paletteIdx) * 0x9E3779B97F4A7C15ull);
        inst.screenX      = screenX;
        inst.screenY      = screenY;
        inst.width        = sizePx;
        inst.height       = sizePx;
        inst.paletteIndex = paletteIdx;
        inst.materialTag  = tileMaterialLut[safeId];
        inst.flipFlags    = flipFlags;
        dst.tiles.push_back(inst);
    }

    // Fills outLayers[0..kBandCount-1] with all currently active Z-bands in ascending zOrder.
    uint32_t exportRenderLayers(std::array<RenderLayer, kBandCount>& outLayers) const {
        uint32_t count = 0;
        for (size_t i = 0; i < kBandCount; ++i) {
            const auto& b = bands[i];
            if (!b.active) continue;
            RenderLayer layer{};
            layer.kind              = b.kind;
            layer.blendMode         = b.blendMode;
            layer.hardwareIndex     = b.hardwareHint;
            layer.zOrder            = b.zOrder;
            layer.scrollX           = b.scrollX;
            layer.scrollY           = b.scrollY;
            layer.colorBuffer.data   = b.rgba.data();
            layer.colorBuffer.width  = canvasWidth;
            layer.colorBuffer.height = canvasHeight;
            layer.colorBuffer.pitch  = canvasWidth * sizeof(uint32_t);
            layer.colorBuffer.format = PixelFormat::RGBA8888;
            layer.materialMask       = b.materials.data();
            layer.materialMaskPitch  = canvasWidth;
            layer.pbrTiles           = b.tiles.empty() ? nullptr : b.tiles.data();
            layer.pbrTileCount       = static_cast<uint32_t>(b.tiles.size());
            outLayers[count++] = layer;
        }
        return count;
    }
};

// Active hook pointer consumed by patched bsnes-hd / native cores
inline PrismPpuTap* g_activeTap = nullptr;

} // namespace bitprism::ppu
