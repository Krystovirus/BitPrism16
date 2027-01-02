# G-Zero World GP (GBC), live two-screen HUD

A cartridge-specific profile is enabled only for the locally verified original
262,144-byte cartridge, CRC32 `2F813033`, SHA-1
`0407a3fc4c8c6711cde8fe9d07860dc3ef075f5e` (identity, not a security claim).
Filename and title matching alone are not used; patched images or other
revisions not matching the full fingerprint keep ordinary rendering.

The single authoritative Game Boy Color emulator renders each source frame
normally. The existing software renderer observes the Window raster coverage
when it draws each segment. Only a **complete** 160×144 frame with all lines
0–111 entirely Background and all lines 112–143 entirely Window qualifies.
The original composed pixels (including original sprite overlays) in that
160×32 HUD are presented on display two at 3× nearest-neighbor, centered in
the 480×320 companion surface. Time, speed, power, rank and map are genuine
current game pixels. There is no shadow copy, duplicate gameplay scene,
recreated proprietary art, ROM patch or emulated memory write.

The actual remaining playfield is 160×112 (256×112 when the fork's native
Wide View is selected). The Window obscures the remaining rows; BitPrism
does not claim to know the scenery underneath. The playfield is centered at
its original pixel aspect in the stable primary 160×144 / 256×144 canvas
(16 rows of matte above and below), no stretching. Unwritten wide margins
remain subject to the existing native Wide renderer rules. Disabling the
second-screen feature or losing the real companion consumer restores the
full native 144 rows on the next frame. Partial or absent window coverage,
including title screens, selections and entry/exit transitions, also
restores normal rendering; an idle logo may appear as before if available.
Pausing in a race retains the raster split when the real HUD stays visible;
the game's own paused values remain frozen. No stale HUD after reset.

## Test evidence and repeatability

On the user's local authorized cartridge, 9,000 frames were observed using
mGBA's actual draw segments. There were 5,440 exact qualifying race frames
(F481–5920) and 3,560 fallback frames, with entry and exit transitions at
F481 and F5921. Pause freezes both frame-region hashes, and resume restored
updating values (30/30 consecutive changed HUD frames sampled). No game
bytes, graphics or audio were copied into the integration/test archives.
Full Android display QA requires the user-provided local cartridge and an
actual second presentation surface; these host observations are not a physical
handheld claim.

For synthetic automated tests on Linux x86_64, install CMake 3.31.x, Make,
GCC and Python 3, then use:

```
bash tests/stage3b/run-gz-raster-regression.sh \
    /path/to/original-d17be905-gbaduo-clean-source.tar.gz \
    native-engine/third_party/gbaduo/gbaduo-restored-source.tar.gz
```

The generator produces an original, silent GBC fixture with geometric
solid-color tiles and a genuine 32-line changing Window. A temporary,
separately built test host accepts its own unique fingerprint; the production
profile is separately tested rejecting that fixture. All visible playfield
pixels are compared with the pre-change baseline, the HUD is checked at all
3×3 output pixels for each source pixel, and menus, unavailable presentation,
disablement, reset and restoration are compared pixel-for-pixel. The
temporary test-only identity is never included in the production native core.
