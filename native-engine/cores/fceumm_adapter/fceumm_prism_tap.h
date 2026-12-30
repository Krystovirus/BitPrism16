#pragma once

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

// Invoked from patched FCEUmm ppu.c inside ResetRL() right BEFORE FCEUPPU_LineUpdate()
// so RefreshAddr & XOffset reflect exact x = 0 scroll registers prior to 2-tile prefetch.
void prism_fceumm_on_reset_rl(int line, uint32_t refreshAddr, uint8_t xOffset, uint8_t ppu0, uint8_t ppu1);

// Invoked from patched FCEUmm ppu.c inside PictureDone() after EndRL() and right BEFORE
// CopySprites(), when bgTarget[0..255] still holds pure unoccluded background pixels
// (bit 6 = colour-0 transparency) and sprLineBuf holds pure unoccluded sprite pixels
// (NULL when SpriteON == 0, spork == 0, or sprites disabled).
void prism_fceumm_on_picture_done(int line, const uint8_t* bgTarget, const uint8_t* sprLineBuf, int sprXMin, int sprXMax);

#ifdef __cplusplus
}
#endif
