<p align="center">
  <img src="docs/branding/bitprism16_hero_banner.png" alt="BITPRISM — RETRO TO ULTRA" width="680" />
</p>

# BitPrism16 — RETRO TO ULTRA (Stage 3A Hybrid Engine)

Гибридный Android-лаунчер и Vulkan 1.1 движок визуального HD-2D / PBR ремастеринга для **универсального NES / Famicom / Dendy / FDS** и **SNES** с поддержкой двухэкранных портативных консолей (**Retroid Pocket Duo**, **AYN Thor** и аналоги), подключёнными эмуляторными ядрами **FCEUmm Prism (`libfceumm_prism_plugin.so`)** и **bsnes-hd (`libbsnes_hd_plugin.so`)**, а также нативным **.NET 11 NativeAOT** ядром **Triforge Trilogy v1.10.1** (*A Link to the Past*, *The Legend of Zelda (1986)*, *Zelda II: The Adventure of Link* — включая русские локализации Chief-Net и ZELDA64RUS).

## Архитектурные модули Stage 3A

* **`plugin-sdk/include/bitprism_runtime.h` (C ABI v2)** — единый кроссплатформенный контракт (`IRuntime`, `LayeredVideoFrame`, `MemoryDomain`, `exportSaveData/importSaveData`) для эмуляторных ядер и нативных портов (`.so` в `nativeLibraryDir`, `16 KB` ELF выравнивание под Android 15+, `useLegacyPackaging = true` под Android 10+ SELinux `W^X`).
* **`native-engine/cores/fceumm_adapter/` (`libfceumm_prism_plugin.so`)** — универсальное ядро **NES / Famicom / Dendy / FDS** на базе чистого git-сабмодуля `libretro/libretro-fceumm` (`250+` мапперов: NROM, MMC1–MMC5, UxROM, CNROM, AxROM, VRC1–7, Sunsoft, Namco 163, Bandai, Dendy-многоигровки, UNIF, NES 2.0 12-bit, FDS `.fds`, отключение лимита 8 спрайтов в строке):
  * **Submodule-clean PPU Z-Tap & Smart `384×240` Widescreen (`patch_fceumm_ppu.cmake`)**: перехватывает `ResetRL` и `PictureDone` в сборочной директории без модификации сабмодуля. На играх с вертикальным или 4-экранным зеркалированием (*Super Mario Bros.*, *Contra*, *Castlevania*, *Ninja Gaiden*) дорисовывает реальную геометрию из неймтейблов и живых банков CHR (`VPage` / `MMC5BGVPage`) в боковые крылья `16:9`, а на горизонтальных/одноэкранных аренах (*Battle City / Танчики*) автоматически центрирует поле с обсидиановыми рамками без дублирования арены (`Smart 16:9` / `Full 16:9` / `4:3`).
  * **Автоотделение HUD & Z-слои**: разделяет `BackgroundFar` (+ behind-BG `SP_BACK` спрайты), `BackgroundMain` (с картой материалов `WaterReflective` / `LavaEmissive` / `FoliageWind` / `SolidOccluder`), `Sprites` (с PixelRamp-рельефом и тенями), автоматический верхний/нижний `Hud` (Sprite-0 / MMC3 сплит) и динамические огни `PointLight2D` из OAM.
  * **Dendy / NTSC / PAL, Save States & FDS**: переключение региона на лету (`Auto` / `NTSC` / `Dendy 50Hz` / `PAL`), 3 слота мгновенных сохранений, авто-флаш батарейного `.sav`, 1-тап переворот стороны диска FDS и живой доступ к `WRAM` (`2048 B`), `SRAM`, `VRAM`, `OAM`, `CGRAM`.
* **`native-engine/cores/bsnes_hd_adapter/` (`libbsnes_hd_plugin.so`)** — реальный адаптер `DerKoun/bsnes-hd` (чистый git-сабмодуль `native-engine/third_party/bsnes-hd`) с SELinux `W^X`-безопасным `libco_safe.c`, перехватом Z-приоритетов + Color Math (`patch_ppu_fast.cmake`) в `416×224` и общим `.srm`-сейвом с Triforge.
* **`triforge-aot/` + `native-engine/cores/triforge_adapter/` (`libtriforge_plugin.so` + `libtriforge_aot_core.so`)** — автономное безголовое C# ядро **Triforge Trilogy v1.10.1** (`1.10.1-aot-prism`), скомпилированное в нативный машинный код `arm64-v8a` через **.NET 11 NativeAOT** для *A Link to the Past* (`426×240`), *The Legend of Zelda (1986)* и *Zelda II* (`384×240`).
* **`native-engine/render/` (Vulkan 1.1 Compositor + 11 SPIR-V шейдеров)**:
  * Динамический канвас до `512×240` с UV-кропом в `prism_tonemap_agx.frag` (`256×240`, `384×240`, `416×224`, `426×240` рендерятся 1:1 по текселям в G-Buffer / JFA / PBR без артефактов).
  * 5-проходный пайплайн: **G-Buffer + Auto Sobel Normals** → **Water SSR + Caustics** → **2D JFA SDF + 2D Radiance Cascades GI** → **Deferred GGX PBR + PixelRamp Sprite Relief & Contact Shadow + CanopyHigh + ColorMath + Dual-Screen HUD Auto-Hide** → **Dual Kawase Bloom + AgX Tonemap** + загрузка кастомных драйверов **Turnip**.
* **`app/.../ui/` & `app/.../dualscreen/`**:
  * Единая быстрая строка режимов графики **`Classic / Modern / Modern HD / UHD 3D`** в Prism Overlay и на 2-м экране.
  * Переключатели ядра на карточке игры: `⚡ NATIVE AOT ⇄ 🎛 BSNES-HD` (ALttP) и `⚡ NATIVE AOT ⇄ 🎛 FCEUMM PRISM` (Zelda 1 / Zelda 2), автоматический фоллбэк на `libfceumm_prism_plugin.so` для любых NES-хаков и переводов.
  * Универсальный 2-экранный **Prism Command Deck** + живые WRAM-профили для *Super Mario Bros.*, *Super Mario Bros. 3*, *Contra*, *Castlevania* и *Battle City (Танчики)*, а также интерактивная карта + Quick-Equip для трилогии Zelda.

## Сборка

```bash
# 1. Клонирование со всеми сабмодулями (bsnes-hd + libretro-fceumm)
git clone --recurse-submodules https://github.com/Krystovirus/BitPrism16.git
cd BitPrism16

# 2. Сборка Triforge NativeAOT (arm64-v8a)
# Windows (PowerShell + .NET 11 + Android NDK r29):
powershell -ExecutionPolicy Bypass -File scripts/build_triforge_aot.ps1 -Rid linux-bionic-arm64
# Linux/macOS:
./scripts/build_triforge_aot.sh

# 3. Сборка Android APK (arm64-v8a)
./gradlew :app:assembleDebug
```
