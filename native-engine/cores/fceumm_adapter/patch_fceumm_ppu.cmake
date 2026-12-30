# Submodule-clean staging script: generates a patched copy of libretro-fceumm's
# src/ppu.c inside the build directory so native-engine/third_party/fceumm stays
# 100% clean in git.
#
# Expected -D variables:
#   FCEUMM_SRC_DIR : path to third_party/fceumm/src
#   OUT_DIR        : build output directory for patched ppu.c

if(NOT FCEUMM_SRC_DIR OR NOT OUT_DIR)
    message(FATAL_ERROR "FCEUMM_SRC_DIR and OUT_DIR must be provided")
endif()

file(MAKE_DIRECTORY "${OUT_DIR}")

file(READ "${FCEUMM_SRC_DIR}/ppu.c" PPU_C)
string(REPLACE "\r\n" "\n" PPU_C "${PPU_C}")

# --- 1. Forward declare Prism PPU Z-Tap hooks right after #include "input.h" ---
set(ANCHOR_INC "#include        \"input.h\"")
string(FIND "${PPU_C}" "${ANCHOR_INC}" POS_INC)
if(POS_INC EQUAL -1)
    message(FATAL_ERROR "Anchor not found in fceumm ppu.c: ${ANCHOR_INC}")
endif()
set(REPLACE_INC "${ANCHOR_INC}\n\n/* BitPrism16 Stage 3A PPU Z-Tap & Smart Widescreen hooks */\nextern void prism_fceumm_on_reset_rl(int line, uint32_t refreshAddr, uint8_t xOffset, uint8_t ppu0, uint8_t ppu1);\nextern void prism_fceumm_on_picture_done(int line, const uint8_t *bgTarget, const uint8_t *sprLineBuf, int sprXMin, int sprXMax);")
string(REPLACE "${ANCHOR_INC}" "${REPLACE_INC}" PPU_C "${PPU_C}")

# --- 2. Hook 1: ResetRL() right BEFORE FCEUPPU_LineUpdate() ---
set(ANCHOR_RESET "\tlinestartts = x6502_count_base;\n\ttofix = 0;\n\tFCEUPPU_LineUpdate();")
string(FIND "${PPU_C}" "${ANCHOR_RESET}" POS_RESET)
if(POS_RESET EQUAL -1)
    message(FATAL_ERROR "Anchor not found in fceumm ppu.c: ResetRL/FCEUPPU_LineUpdate")
endif()
set(REPLACE_RESET "\tlinestartts = x6502_count_base;\n\ttofix = 0;\n\tif (XBuf && target >= XBuf) {\n\t\tint prism_line = (int)((target - XBuf) >> 8);\n\t\tif ((unsigned)prism_line < 240u)\n\t\t\tprism_fceumm_on_reset_rl(prism_line, RefreshAddr, XOffset, PPU[0], PPU[1]);\n\t}\n\tFCEUPPU_LineUpdate();")
string(REPLACE "${ANCHOR_RESET}" "${REPLACE_RESET}" PPU_C "${PPU_C}")

# --- 3. Hook 2: PictureDone() right BEFORE CopySprites(target) ---
set(ANCHOR_PIC "\tif (SpriteON)\n\t\tCopySprites(target);")
string(FIND "${PPU_C}" "${ANCHOR_PIC}" POS_PIC)
if(POS_PIC EQUAL -1)
    message(FATAL_ERROR "Anchor not found in fceumm ppu.c: PictureDone/CopySprites")
endif()
set(REPLACE_PIC "\tif ((unsigned)scanline < 240u) {\n\t\tconst uint8_t *prism_spr = (SpriteON && spork && !(rendis & 1)) ? sprlinebuf : (const uint8_t *)0;\n\t\tprism_fceumm_on_picture_done(scanline, target, prism_spr, spr_xmin, spr_xmax);\n\t}\n\tif (SpriteON)\n\t\tCopySprites(target);")
string(REPLACE "${ANCHOR_PIC}" "${REPLACE_PIC}" PPU_C "${PPU_C}")

file(WRITE "${OUT_DIR}/ppu.c" "${PPU_C}")
message(STATUS "BitPrism16: generated submodule-clean patched fceumm ppu.c in ${OUT_DIR}")
