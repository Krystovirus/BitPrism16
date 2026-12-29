#pragma once

#include "prism_ppu_tap.h"

#include <cstdint>

namespace bitprism::ppu {

// NES PPU priority-aware tap helper (Mesen adapter & NES native ports).
// Handles:
//  - OAM attribute bit 5 (behind-background sprites -> BackdropFar behind opaque BG)
//  - Scanline / Sprite-0 HUD split regions (top or bottom status bar -> HudOverlay)
//  - Deterministic FNV-1a 64-bit tile hashing over 16-byte 2bpp CHR data + 4 RGB palette entries
//    (works seamlessly for both CHR-ROM and CHR-RAM games like Zelda 1 & Zelda II!)
class MesenPpuTap {
public:
    PrismPpuTap baseTap;
    uint32_t hudTopEndY    = 0;   // e.g. 56 for Zelda 1 status bar, 32 for Zelda 2
    uint32_t hudBottomBegY = 240; // e.g. 200 for SMB3 bottom HUD

    void allocate() { baseTap.allocate(); }

    void beginFrame(uint32_t w, uint32_t h) {
        baseTap.beginFrame(w, h);
    }

    static inline uint64_t hashNes2bppTile(const uint8_t chr16[16], const uint32_t pal4[4]) {
        uint64_t h = 0xCBF29CE484222325ull;
        for (int i = 0; i < 16; ++i) {
            h ^= static_cast<uint64_t>(chr16[i]);
            h *= 0x100000001B3ull;
        }
        for (int i = 0; i < 4; ++i) {
            h ^= static_cast<uint64_t>(pal4[i]);
            h *= 0x100000001B3ull;
        }
        return (h == 0u) ? 1u : h;
    }

    inline bool isHudScanline(uint32_t y) const {
        return (y < hudTopEndY) || (y >= hudBottomBegY);
    }

    inline void writeBgPixel(uint32_t x, uint32_t y, uint32_t rgba8888, uint8_t materialTag = 0u) {
        const PrismBand band = isHudScanline(y) ? PrismBand::HudOverlay : PrismBand::WorldLow;
        baseTap.writeBandPixel(band, x, y, rgba8888, materialTag);
    }

    inline void writeSpritePixel(uint32_t x, uint32_t y, uint32_t rgba8888,
                                 bool behindBackground, uint8_t materialTag = 0u) {
        if (isHudScanline(y)) {
            baseTap.writeBandPixel(PrismBand::HudOverlay, x, y, rgba8888, materialTag);
            return;
        }
        const PrismBand band = behindBackground ? PrismBand::BackdropFar : PrismBand::MainSprites;
        baseTap.writeBandPixel(band, x, y, rgba8888, materialTag);
    }
};

} // namespace bitprism::ppu
