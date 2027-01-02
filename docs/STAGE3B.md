> **0.3.2 Restored** | [Private build, installation, firmware and tests](../RESTORED-RU.md). The historical Stage 3B notes below describe the base release.

# Stage 3B: handheld route (0.3.1-stage3b / 301)

- Base: BitPrism16 071f1fe97ac37ee5d2c25ff37ebb7830f8286ce2. user fork branch gba-duo v1.0.1 e2a52188f0ebe5689b8ee97db3a1638eadec917a with the local hot-toggle and native Wide bridge patches; mGBA 143adf5aa2a60c6036810b0cd72445e13d74b0e6 with the fork's pinned build patches.
- Choose the ROM folder with the Android folder picker. Select the GB, GBC or GBA library tab and launch an individual .gb, .gbc or .gba game. Do not select a ZIP or BIOS. No commercial games, music, BIOS or saves are supplied.
- Independent companion: gba-duo's own hidden emulation copy produces a map / HUD / encounter view on supported games. The libretro bridge sends distinct rectangles for the game and companion. Genuine captured title pictures are available in the exact fork as idle content; they are not advertised as maps. When no actual picture is available the second display explicitly reports that, and gameplay remains on the primary display. Turning the companion off clears its frame.
- Original source raster: 160×144 GB/GBC, 240×160 GBA; native Wide View: 256×144 GB/GBC or 284×160 GBA; second view 480×320. Main video goes through the existing Vulkan 1.1 compositor. Ultra draws a 96×64-cell perspective mesh (12,288 triangles) with luminance-derived vertex heights; Classic/Modern/Modern HD remain flat. This is relief of the original composed image, not layered mGBA PPU output or a reconstructed 3D game. The final surface follows the display resolution, not an unconditional 4K framebuffer.
- Battery SRAM/flash/EEPROM is distinct from emulator savestates. Per-ROM/per-platform files are battery.sav and, when supported, battery.rtc. The adapter flushes changed bytes every 300 emulated frames and at orderly shutdown; abrupt termination can lose changes since the preceding flush. No rewind, quickstate or cheat capability is advertised by the new plugin.

## Build and installation
Start from the full source archive or exact release tag. The modified bsnes, FCEUmm and handheld source archives are included in this tree; do not populate older submodules or substitute unmodified upstream binaries. In Linux or WSL install JDK 17, Android SDK 35, build-tools 36, CMake 3.31.6 and Linux Android NDK r29 (29.0.14206865), plus .NET SDK 11.0.101 and its NativeAOT 11.0.1 runtime/host compiler. A Windows Gradle host can use the generated core in its identical checkout; run the shell recipe with a Linux NDK, *not* NDK's Windows clang.

    export ANDROID_NDK_HOME="$ANDROID_HOME/ndk/29.0.14206865"
    export PATH="$ANDROID_HOME/cmake/3.31.6/bin:$PATH"
    bash scripts/build_gbaduo_core.sh
    bash scripts/build_triforge_aot.sh
    bash gradlew :app:assemblePrerelease

The first recipe puts libgbaduo_core.so in app/src/main/jniLibs/arm64-v8a/. Its wrapper libgbaduo_plugin.so is built by CMake. No downloading at app runtime. Use a matching signing key to update an existing installation. Back up saves before uninstalling any previous copy.

## What was exercised
The real host ABI router, BitPrism wrapper and patched core were run together, with original homebrew and no external ROM. Test sources: tests/stage3b/. Original GBA fixture source is silent. The upstream GB test generator emits an isolated steady diagnostic tone; no music recording or score is used. GBC's test-map profile captures pixels in its own hidden emulator, not by reading a mock buffer. The upstream core additionally has its own independent regression suite.

To repeat after building the host gba-duo core and running its make core-check, from this tree (adapt paths):

    export DUO=/path/to/gba-duo
    work=$(mktemp -d)
    ln -s "$DUO/build/host/gba_ds_libretro.so" "$work/libgbaduo_core.so"
    c++ -std=c++20 -fPIC -shared -fvisibility=hidden -Iplugin-sdk/include -Inative-engine/third_party/gbaduo native-engine/cores/gbaduo_adapter/gbaduo_runtime.cpp -ldl -o "$work/libgbaduo_plugin.so"
    c++ -std=c++20 -Iplugin-sdk/include -Inative-engine tests/stage3b/adapter_smoke.cpp native-engine/router/runtime_router.cpp -ldl -o "$work/test"
    "$ANDROID_NDK_HOME/toolchains/llvm/prebuilt/linux-x86_64/bin/clang" --target=arm-none-eabi -mcpu=arm7tdmi -nostdlib -Wl,-Ttext=0x08000000 -Wl,--oformat=binary tests/stage3b/gba-color.s -o "$work/color.gba"
    LD_LIBRARY_PATH="$work" "$work/test" "$work/libgbaduo_plugin.so" "$DUO/build/host/gbtest" "$work/color.gba" "$work/empty-saves"

Observed: GB 320 frames, GBC map 659 frames including native Wide/Original and detach/reattach, 2×320 GB RTC/SRAM frames across two loads, GBA 323 frames including a red to green input transition. Stock ABI v2 sandbox and BPPK smoke remained green. Host checks do not replace physical Android/Retroid Vulkan, multi-display or controller validation.

## Licences / publication
The original BitPrism16 software is GPL-3.0-only. Third-party notices and terms remain unchanged; see app/src/main/assets/licenses/ and [installation notes](STAGE3B-INSTALL.md). Use the matching release sources and local build recipes. [Firmware import](FIRMWARE-IMPORT.md) is optional for ordinary SNES/NES and required for certain hardware.

### Companion concurrency regression
Android QA found that the original UI poll could wait behind a slow GPU draw. The revised runtime copies one immutable frame to a separate mailbox before submitting Vulkan outside the runtime lock. UI reads use try-lock and keep shared ownership; disabling or resetting the route invalidates pending writes by epoch. The handheld option change is applied by the emulation thread. The actual GBC-profile test `tests/stage3b/mailbox_smoke.cpp` confirms 1000 nonblocking polls during a simulated 350 ms render, real map pixels after detach/reattach, rejection of a stale capture, clearing on unload and snapshot lifetime after dlclose. This is a concurrency regression test on the real host emulator, not an Android performance claim.

    c++ -std=c++20 -Iplugin-sdk/include -Inative-engine tests/stage3b/mailbox_smoke.cpp native-engine/router/runtime_router.cpp -ldl -pthread -o "$work/mailbox"
    LD_LIBRARY_PATH="$work" "$work/mailbox" "$work/libgbaduo_plugin.so" "$DUO/build/host/gbtest/gbads-test-map.gbc" "$work/mailbox-saves"

### Touch controls and gamepads
Long horizontal L and R touch shoulder buttons are allocated at the top corners of the playfield without overlapping the regular button clusters. A physical gamepad/joystick detected through Android InputManager temporarily hides **only** the gameplay touch controls. The saved manual touch preference does not change; controls return on disconnect if previously enabled. Menu controls and the companion do not disappear. Per-device pressed masks and analog state are released on device removal, when opening the menu and when the activity loses input focus. The additional Kotlin input/geometry checks are in `scripts/Stage3BInputOverlaySmoke.java`.


### Cold start and hot companion route
The inherited handheld implementation only constructs profile workers during game load or a compilation subgame change; toggling its option alone did not open them. The supplied `native-engine/third_party/gbaduo/gbaduo-live-toggle.patch` now reconfigures the second-screen module without resetting the player's core, restores hidden layers/game HUD on detach, and invalidates obsolete pictures. The source recipe applies this patch to the pinned upstream tree before compiling. The included corresponding-source archive contains these changes, not the previous stock core. For the final prerelease use its published checksums, not earlier private test binaries. Direct host probe `tests/stage3b/hot-toggle-probe.c` verified initial disabled frames, real captured white/blue map pixels after enabling, disable and re-enable, player-selected checkerboard surviving routing changes, and later SELECT returning the main display to gameplay stripes; all prior adapter tests passed with the patched core.

### Clean shader build
Gradle compiles twelve GLSL shaders with the selected Android NDK's glslc before asset merging. CMake does not write competing files during Gradle-driven builds. Standalone CMake retains its explicit shader generation target. Generated SPIR-V files are not versioned.

### Native Wide View (GBA, GB, GBC)
Uses the fork's actual `emu_wide_*` implementation: two additional native GBA renderers replay video-hardware writes with offsets of 22 pixels to each side. The original 240×160 remains unscaled in the middle; the resulting 284×160 raster (1.775:1, the native even-pixel approximation of 16:9) passes through the same selectable Vulkan presentation. The native second-screen view stays 480×320. This is not a stretched 3:2 image.

- **Авто:** applies the user's title/platform compatibility recommendations (37 positive exact matches enable native Wide; all other titles defer to original/marker). A manually selected mode overrides them and is keyed by cartridge SHA-256. For GBA without a positive observation, Auto recognizes a 16:9 `GBADS-WIDESCREEN` marker in the loaded ROM; a normal or differently marked cartridge remains at original 240×160. A locally patched cartridge is supported; this app does not fetch ROMs or automatically download widescreen patches.
- **Native 16:9 · preview:** explicitly enables the native extra renderers even for an unpatched GBA cartridge, as the fork's developer Wide View does. The extra margins show whatever the game actually has in its PPU; some games will reveal missing scenery, repeated HUD or garbage. A compatible game-specific widescreen patch is the way to fix such games.
- **Оригинал 3:2:** original native 240×160. GB/GBC original is 160×144; their own Native 16:9 choice is 256×144. NES/SNES retain their own widescreen settings.

Actual source width/height is published atomically from the main frame; Android matches SurfaceView aspect and Vulkan fits/clears the swapchain while a resize is in flight. The separate companion still uses its independent 480×320 view. No new IRuntime virtual slots or ABI changes.

The original synthetic `tools/widetest` fixture from gba-duo proves that the wide centre is bit-identical to the narrow rendering: 0 differences across 38,400 centre pixels after 100 emulated frames; 6,952 of 7,040 extra pixels differ from the adjacent centre edges (not an edge duplication). Native marker auto, forced preview, return to original, hot mode changes and GB/GBC wide were exercised in `tests/stage3b/wide_adapter_smoke.cpp`. A 16:10 marker remains narrow in this 16:9 integration. Existing GB/GBC/GBA, mapped secondary and battery/RTC tests passed again.


### Exact user's GBA Duo fork
The final build pins branch `gba-duo` release 1.0.1 at `e2a52188f0ebe5689b8ee97db3a1638eadec917a` (28 commits ahead of its upstream main `44b9929`), not the repository's default main. Its actual GB/GBC renderers replay native tile-map/sprite renderer writes with offsets of ±48 pixels. The output is 256×144, with the original 160×144 center unchanged. Unwritten or stale tiles and the Game Boy window regions can intentionally appear black. These are native PPU margins, not reconstructed offscreen game data. Native GB/GBC Wide is selectable; Original uses 160×144 and auto falls back to original unless compatibility recommends wide.

The independent real adapter regression found 0 differences in 23,040 center pixels for each GB and GBC synthetic fixture; each produced 10,368 of 13,824 additional pixels differing from the original edges. Switching to Wide and back preserves the running cartridge. The adapter regression also compared all 153,600 pixels of the actual independent GBC map before and during Wide: byte-exact. The GBA test still matched 38,400 center pixels with 6,952 distinct wing pixels. Newly inherited branch map profiles include Link's Awakening DX, Oracle of Seasons, Oracle of Ages, Pokémon Crystal, Gold/Silver, and its normal DMG startup palettes. Commercial titles themselves were not distributed or individually verified. Title extraction fallback is tested via an original silent stationary three-band homebrew (`tests/stage3b/gba-title.s`, `title_adapter_smoke.cpp`): the actual background extractor produced a real independent 480×320 picture with three colors; the route was cleared when disabled. Grey/empty fallback is not published as authentic title/map content.


### User-supplied compatibility table
The bundled empirical observations contain all 122 titles (GB 30, GBC 72, GBA 20): 37 recommended to enable Wide, 24 to disable, 61 unnecessary. The exact uploaded CSV is preserved in the source kit with its hash and exact per-cell verification against the indexed runtime's table. Platform and complete title including release/translation tags must match; there is no ROM-hash claim and no fuzzy match. A manual selection is saved per actual cartridge SHA-256 + platform; Auto on an exact positive title selects native Wide, while unknown and negative/neutral titles use the original size unless a valid intentional GBA 16:9 marker requests Wide. See [Stage 3B Wide compatibility](STAGE3B-WIDE-COMPATIBILITY.md). The bundled data is local user-supplied evidence, not newly tested commercial-ROM support.

## Triforge Zelda II: local cartridge execution
The NativeAOT game renderer, audio, companion panel and save handling remain.
The eight older static program-bank translations are not included. Native
execution reads the locally imported cartridge's program bytes. Known US
and Russian checksums or a matching original executable fingerprint enable
native mode. Unvalidated versions fall back to the NES core with an explicit
notification; native-specific extensions cannot be promised for those versions.

Seven synthetic groups are repeatable without commercial data:
`dotnet run --project tests/stage3b/zelda2-runtime/Host.csproj -c Release -- synthetic`.
The authorized local Russian version was checked over a 2,280-frame input
route including registration, side view, overworld, audio and live companion.
The frame-by-frame digests matched the earlier native route; disposable
states exchanged in both directions reproduced 210 frames after restore.
This is not a full game completion or certification of all revisions.
See [test instructions](../tests/stage3b/zelda2-runtime/README.md).
Rebuild the NativeAOT library; the exact binary must export
`tf_has_z2_cartridge_executor`. Do not reuse an old NativeAOT library.
