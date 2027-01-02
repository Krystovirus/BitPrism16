/* Compile with -I pointing at the extracted gba-duo/src directory. */
#include "gb_race_hud.h"
#include <assert.h>
#include <stdio.h>
int main(void) {
    GbRaceRaster f = {0};
    uint32_t src[144*176], hud[32*160];
    for (unsigned i=0; i<144*176; ++i) src[i]=0x100000u+i;
    for (int y=0; y<144; ++y) {
        const unsigned layer = y<112 ? RACE_LINE_BG : RACE_LINE_WINDOW;
        gb_race_raster_add(&f,y,0,11,layer);
        gb_race_raster_add(&f,y,11,160,layer);
        if (y<143) assert(!gb_race_raster_match(&f));
    }
    assert(gb_race_raster_match(&f));
    gb_race_copy_hud(hud,src+8,176);
    for (unsigned i=0; i<32*160; ++i)
        assert(hud[i]==src[8+(112+i/160)*176+i%160]);
    f.kind[112] |= RACE_LINE_BG;
    assert(!gb_race_raster_match(&f));
    f.kind[112] = RACE_LINE_WINDOW;
    gb_race_raster_add(&f,113,0,160,RACE_LINE_WINDOW);
    assert(!gb_race_raster_match(&f));
    puts("PASS G-Zero 5120 HUD pixels with stride, incomplete, mixed and overlapping lines");
}
