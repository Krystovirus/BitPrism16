# Submodule-clean staging script: generates patched copies of bsnes-hd's
# ppu-fast/ppu.cpp and ppu-fast/line.cpp inside the build directory so
# native-engine/third_party/bsnes-hd stays 100% clean in git.
#
# Expected -D variables:
#   BSNES_PPU_FAST_DIR : path to third_party/bsnes-hd/bsnes/sfc/ppu-fast
#   OUT_DIR            : build output directory for patched ppu.cpp & line.cpp

if(NOT BSNES_PPU_FAST_DIR OR NOT OUT_DIR)
    message(FATAL_ERROR "BSNES_PPU_FAST_DIR and OUT_DIR must be provided")
endif()

file(MAKE_DIRECTORY "${OUT_DIR}")

# --- 1. Patch ppu.cpp to include prism_ppu_tap.h before bsnes macros ---
file(READ "${BSNES_PPU_FAST_DIR}/ppu.cpp" PPU_CPP)
set(PPU_CPP_PREFIX "#include \"cores/ppu_tap/prism_ppu_tap.h\"\n#include <cstring>\nnamespace bp_tap = ::bitprism::ppu;\n\n")
file(WRITE "${OUT_DIR}/ppu.cpp" "${PPU_CPP_PREFIX}${PPU_CPP}")

# --- 2. Patch line.cpp with Z-Priority + Color Math unoccluded tap ---
file(READ "${BSNES_PPU_FAST_DIR}/line.cpp" LINE_CPP)

set(PRISM_HELPERS [=[
// --- BitPrism16 Z-Priority + Color Math Scanline Tap (auto-injected) ---
namespace {

static uint8_t g_prismBandPrio[240][bp_tap::kBandCount][bp_tap::kMaxCanvasW];

inline uint8_t prismClassifyXrgbMaterial(uint32_t xrgb) {
  const uint32_t r = (xrgb >> 16) & 0xFFu;
  const uint32_t g = (xrgb >>  8) & 0xFFu;
  const uint32_t b = (xrgb >>  0) & 0xFFu;
  if (b > r + 42u && b >= g && b >= 85u) {
    return static_cast<uint8_t>(::bitprism::MaterialTag::WaterReflective);
  }
  if (r >= 185u && r > g + 55u && b < 50u) {
    return static_cast<uint8_t>(::bitprism::MaterialTag::LavaEmissive);
  }
  if (g > r + 26u && g > b + 26u && g >= 72u) {
    return static_cast<uint8_t>(::bitprism::MaterialTag::FoliageWind);
  }
  if (r + g + b <= 62u) {
    return static_cast<uint8_t>(::bitprism::MaterialTag::SolidOccluder);
  }
  return static_cast<uint8_t>(::bitprism::MaterialTag::Default);
}

inline uint32_t prismXrgbToRgba8888(uint32_t xrgb, uint8_t alpha = 255u) {
  return bp_tap::packRgba8888(
      static_cast<uint8_t>((xrgb >> 16) & 0xFFu),
      static_cast<uint8_t>((xrgb >>  8) & 0xFFu),
      static_cast<uint8_t>((xrgb >>  0) & 0xFFu),
      alpha);
}

inline void prismBeginLine(uint lineY, const PPU::IO& io, uint ws, bp_tap::PrismPpuTap* tap) {
  if (!tap || lineY >= 240u) return;
  std::memset(g_prismBandPrio[lineY], 0, sizeof(g_prismBandPrio[lineY]));
  const uint32_t lineW = 256u + 2u * ws;
  if (lineW <= bp_tap::kMaxCanvasW && tap->canvasWidth != lineW) {
    tap->canvasWidth = lineW;
  }
  if (lineY == 112u) {
    auto& world = tap->bands[static_cast<size_t>(bp_tap::PrismBand::WorldLow)];
    if (io.bgMode == 7u) {
      world.scrollX = static_cast<float>(io.mode7.hoffset & 0x3FFu);
      world.scrollY = static_cast<float>(io.mode7.voffset & 0x3FFu);
    } else {
      world.scrollX = static_cast<float>(io.bg2.hoffset & 0x3FFu);
      world.scrollY = static_cast<float>(io.bg2.voffset & 0x3FFu);
    }
  }
}

inline void prismRecordAbovePixel(uint lineY, int screenX, const PPU::IO& io,
                                  uint8_t source, uint8_t priority, uint32_t xrgb,
                                  bp_tap::PrismPpuTap* tap) {
  if (!tap || lineY >= 240u || screenX < 0) return;
  const uint32_t ux = static_cast<uint32_t>(screenX);
  if (ux >= tap->canvasWidth || ux >= bp_tap::kMaxCanvasW) return;

  using bp_tap::PrismBand;
  PrismBand band = PrismBand::WorldLow;
  if (source == PPU::Source::BG3) {
    if (io.bgMode == 1u && io.bgPriority && priority == io.bg3.priority[1]) {
      band = PrismBand::HudOverlay;
    } else {
      band = PrismBand::BackdropFar;
    }
  } else if (source == PPU::Source::BG4 || source == PPU::Source::COL) {
    band = PrismBand::BackdropFar;
  } else if (source == PPU::Source::OBJ1 || source == PPU::Source::OBJ2) {
    band = PrismBand::MainSprites;
  } else if (source == PPU::Source::BG1 || source == PPU::Source::BG2) {
    const uint8_t hiPrio = (source == PPU::Source::BG1) ? io.bg1.priority[1] : io.bg2.priority[1];
    if (io.bgMode != 7u && hiPrio > 0u && priority == hiPrio && priority > io.obj.priority[1]) {
      band = PrismBand::CanopyHigh;
    } else {
      band = PrismBand::WorldLow;
    }
  }

  const size_t bi = static_cast<size_t>(band);
  const uint8_t encodedPrio = static_cast<uint8_t>(priority + 1u);
  if (encodedPrio >= g_prismBandPrio[lineY][bi][ux]) {
    g_prismBandPrio[lineY][bi][ux] = encodedPrio;
    const uint8_t mat = (band == PrismBand::WorldLow) ? prismClassifyXrgbMaterial(xrgb) : 0u;
    tap->writeBandPixel(band, ux, lineY, prismXrgbToRgba8888(xrgb, 255u), mat);
  }
}

inline void prismFinalizeLine(uint lineY, const PPU::IO& io, uint ws, uint scale,
                              const PPU::Pixel* above, const PPU::Pixel* below,
                              const bool* windowAbove, const bool* windowBelow,
                              uint32_t aboveBackdropXrgb, uint32_t fixedColorXrgb,
                              bp_tap::PrismPpuTap* tap) {
  if (!tap || lineY >= 240u) return;
  const uint32_t w = std::min<uint32_t>(256u + 2u * ws, tap->canvasWidth);
  const size_t worldIdx = static_cast<size_t>(bp_tap::PrismBand::WorldLow);
  const uint32_t backdropRgba = prismXrgbToRgba8888(aboveBackdropXrgb, 255u);
  const uint8_t backdropMat = prismClassifyXrgbMaterial(aboveBackdropXrgb);

  auto& worldBand = tap->bands[worldIdx];
  const size_t rowBase = static_cast<size_t>(lineY) * tap->canvasWidth;

  for (uint32_t x = 0; x < w; ++x) {
    const uint32_t sampleIdx = x * scale;
    // Ensure WorldLow has base backdrop coverage behind sprites/HUD
    if (worldBand.rgba[rowBase + x] == 0u) {
      worldBand.active = true;
      worldBand.rgba[rowBase + x] = backdropRgba;
      worldBand.materials[rowBase + x] = backdropMat;
    }

    // Capture SNES Subscreen / Fixed Color Math (lantern cones, Lost Woods fog, windows)
    const auto& a = above[sampleIdx];
    const auto& b = below[sampleIdx];
    if (windowBelow[sampleIdx] && io.col.enable[a.source]) {
      const bool useSubPixel = (io.col.blendMode != 0);
      const bool hasMathColor = useSubPixel ? (b.source != PPU::Source::COL) : (fixedColorXrgb != 0u);
      if (hasMathColor) {
        const uint32_t fxXrgb = useSubPixel ? b.color : fixedColorXrgb;
        if (fxXrgb != 0u) {
          const uint8_t fxAlpha = io.col.halve ? 115u : 155u;
          tap->setColorMathBlendMode(
              io.col.mathMode ? ::bitprism::LayerBlendMode::SubtractiveHalf
                              : ::bitprism::LayerBlendMode::Additive);
          tap->writeBandPixel(bp_tap::PrismBand::ColorMathSubscreen,
                              x, lineY, prismXrgbToRgba8888(fxXrgb, fxAlpha), 0u);
        }
      }
    }
  }
}

} // namespace
]=])

# Inject helpers right after #include <emulator/hdtoolkit.hpp>
set(ANCHOR_TOP "#include <emulator/hdtoolkit.hpp>")
string(FIND "${LINE_CPP}" "${ANCHOR_TOP}" POS_TOP)
if(POS_TOP EQUAL -1)
    message(FATAL_ERROR "Anchor not found in bsnes-hd line.cpp: ${ANCHOR_TOP}")
endif()
string(REPLACE "${ANCHOR_TOP}" "${ANCHOR_TOP}\n${PRISM_HELPERS}" LINE_CPP "${LINE_CPP}")

# Inject prismBeginLine in PPU::Line::render right after displayDisable early-out
set(ANCHOR_BEGIN "  if(io.displayDisable) {\n    memory::fill<uint32>(output, width);\n    return;\n  }")
string(REPLACE "\r\n" "\n" LINE_CPP "${LINE_CPP}")
string(FIND "${LINE_CPP}" "${ANCHOR_BEGIN}" POS_BEGIN)
if(POS_BEGIN EQUAL -1)
    message(FATAL_ERROR "Anchor not found in bsnes-hd line.cpp: displayDisable block")
endif()
set(REPLACE_BEGIN "${ANCHOR_BEGIN}\n  if (auto* bpTap = bp_tap::g_activeTap) {\n    prismBeginLine(this->y, io, hd ? ppu.widescreen() : 0u, bpTap);\n  }")
string(REPLACE "${ANCHOR_BEGIN}" "${REPLACE_BEGIN}" LINE_CPP "${LINE_CPP}")

# Inject prismFinalizeLine before delete[] bgFixedColors
set(ANCHOR_END "  delete [] bgFixedColors;\n  delete [] belowColors;")
string(FIND "${LINE_CPP}" "${ANCHOR_END}" POS_END)
if(POS_END EQUAL -1)
    message(FATAL_ERROR "Anchor not found in bsnes-hd line.cpp: delete[] bgFixedColors")
endif()
set(REPLACE_END "  if (auto* bpTap = bp_tap::g_activeTap) {\n    prismFinalizeLine(this->y, io, hd ? ppu.widescreen() : 0u, hd ? scale : 1u,\n                      above, below, windowAbove, windowBelow, aboveColor, bgFixedColors[0], bpTap);\n  }\n  delete [] bgFixedColors;\n  delete [] belowColors;")
string(REPLACE "${ANCHOR_END}" "${REPLACE_END}" LINE_CPP "${LINE_CPP}")

# Inject non-HD hook inside PPU::Line::plotAbove
set(ANCHOR_PLOT_ABOVE "auto PPU::Line::plotAbove(int x, uint8 source, uint8 priority, uint32 color) -> void {\n  if(ppu.hd() || ppu.ss()) return plotHD(above, x, source, priority, color, false, false);\n  if(priority > above[x].priority) above[x] = {source, priority, color};\n}")
string(FIND "${LINE_CPP}" "${ANCHOR_PLOT_ABOVE}" POS_PA)
if(POS_PA EQUAL -1)
    message(FATAL_ERROR "Anchor not found in bsnes-hd line.cpp: plotAbove")
endif()
set(REPLACE_PLOT_ABOVE "auto PPU::Line::plotAbove(int x, uint8 source, uint8 priority, uint32 color) -> void {\n  if(ppu.hd() || ppu.ss()) return plotHD(above, x, source, priority, color, false, false);\n  if (auto* bpTap = bp_tap::g_activeTap) {\n    prismRecordAbovePixel(this->y, x, io, source, priority, color, bpTap);\n  }\n  if(priority > above[x].priority) above[x] = {source, priority, color};\n}")
string(REPLACE "${ANCHOR_PLOT_ABOVE}" "${REPLACE_PLOT_ABOVE}" LINE_CPP "${LINE_CPP}")

# Inject HD hook inside PPU::Line::plotHD (main screen `pixel == above`)
set(ANCHOR_PLOT_HD "auto PPU::Line::plotHD(Pixel* pixel, int x, uint8 source, uint8 priority, uint32 color, bool hires, bool subpixel) -> void {\n  int scale = ppu.hdScale();")
string(FIND "${LINE_CPP}" "${ANCHOR_PLOT_HD}" POS_PHD)
if(POS_PHD EQUAL -1)
    message(FATAL_ERROR "Anchor not found in bsnes-hd line.cpp: plotHD")
endif()
set(REPLACE_PLOT_HD "auto PPU::Line::plotHD(Pixel* pixel, int x, uint8 source, uint8 priority, uint32 color, bool hires, bool subpixel) -> void {\n  if (pixel == above) {\n    if (auto* bpTap = bp_tap::g_activeTap) {\n      prismRecordAbovePixel(this->y, x + static_cast<int>(ppu.widescreen()), io, source, priority, color, bpTap);\n    }\n  }\n  int scale = ppu.hdScale();")
string(REPLACE "${ANCHOR_PLOT_HD}" "${REPLACE_PLOT_HD}" LINE_CPP "${LINE_CPP}")

file(WRITE "${OUT_DIR}/line.cpp" "${LINE_CPP}")
message(STATUS "BitPrism16: generated submodule-clean patched ppu-fast in ${OUT_DIR}")
