<p align="center">
  <img src="docs/branding/bitprism16_hero_banner.png" alt="BITPRISM — RETRO TO ULTRA" width="100%" />
</p>

<p align="center">
  <img src="docs/branding/bitprism16_app_icon.png" alt="BitPrism16 App Icon" width="84" />
</p>

# BitPrism16 — RETRO TO ULTRA (Stage 2 Hybrid Engine)

Гибридный Android-лаунчер и Vulkan 1.1 движок визуального HD-2D / PBR ремастеринга для NES/SNES с поддержкой двухэкранных портативных консолей (**Retroid Pocket Duo**, **AYN Thor** и аналоги), подключённым эмуляторным ядром **bsnes-hd (Prism PPU Z-Tap)** и нативным **.NET 11 NativeAOT** ядром **Triforge Trilogy v1.10.1** (*A Link to the Past*, *The Legend of Zelda (1986)*, *Zelda II: The Adventure of Link* — включая русские локализации Chief-Net и ZELDA64RUS).

## Архитектурные модули Stage 2

* **`plugin-sdk/include/bitprism_runtime.h` (C ABI v2)** — единый кроссплатформенный контракт (`IRuntime`, `LayeredVideoFrame`, `MemoryDomain`, `exportSaveData/importSaveData`) для эмуляторных ядер и нативных портов (`.so` в `nativeLibraryDir`, `16 KB` ELF выравнивание под Android 15+, `useLegacyPackaging = true` под Android 10+ SELinux `W^X`).
* **`native-engine/cores/bsnes_hd_adapter/` (`libbsnes_hd_plugin.so`)** — реальный адаптер `DerKoun/bsnes-hd` (подключён как чистый git-сабмодуль `native-engine/third_party/bsnes-hd`):
  * **Android 10–15 SELinux `W^X`-безопасный `libco_safe.c`**: ассемблерная секция `.text` на `aarch64` без вызова `mprotect(..., PROT_EXEC)` по `.rodata`.
  * **Submodule-clean Z-Priority + Color Math PPU Tap (`patch_ppu_fast.cmake`)**: перехватывает `PPUfast::Line` в сборочной директории без изменения файлов сабмодуля и раскладывает пиксели на неперекрытые семантические слои (`BackdropFar`, `WorldLow`, `MainSprites`, `CanopyHigh`, `ColorMathSubscreen`, `HudOverlay`) в 16:9 widescreen (`416×224`).
  * Полный доступ к `WRAM` (`128 KB`), `SRAM`, `VRAM`, `CGRAM`, единый `.srm`-сейв `snes_zelda_alttp.srm` и WRAM-хук фонаря Линка для 2D GI.
* **`triforge-aot/` + `native-engine/cores/triforge_adapter/` (`libtriforge_plugin.so` + `libtriforge_aot_core.so`)** — автономное безголовое C# ядро **Triforge Trilogy v1.10.1** (`1.10.1-aot-prism`), скомпилированное в нативный машинный код `arm64-v8a` через **.NET 11 NativeAOT** (`0` внешних NuGet-зависимостей):
  * **A Link to the Past** (`.sfc`/`.smc`, включая RU Chief-Net): `426×240` widescreen, автосборка ассетов из пользовательского ROM (`GameDataBuilder v21/v22`) в кэш, разделённые слои `BackgroundMain` / `Sprites` (`enhObj`) / `Foreground` (кроны) / `Hud` (`hudApartPixels`), динамический свет факелов и единый `8192`-байтный `.srm`-сейв, на 100% совместимый с `libbsnes_hd_plugin.so` («Prism-Upgrade»).
  * **The Legend of Zelda (1986)** и **Zelda II: The Adventure of Link** (`.nes`, включая RU ZELDA64RUS): `384×240` widescreen, `NesTables.bin`, `Modern` объёмный рельеф (`Grain` / `Round` / `Redden`), `CountersAway` для 2-го экрана, `StateKeeper`, разделённый захват слоёв `ClassicPicture.CapturePrismLayers`, `44100 Hz` стерео NES APU и живое `WRAM`-зеркало (`2048 B`) для 2-го экрана.
* **`native-engine/render/` (Vulkan 1.1 Compositor + 11 SPIR-V шейдеров)**:
  * Динамический канвас до `512×240` с UV-кропом в `prism_tonemap_agx.frag` (`256×224`, `384×240`, `416×224`, `426×240`, `512×240` рендерятся 1:1 по текселям в G-Buffer / JFA / PBR без артефактов масштабирования).
  * Загрузка кастомных Vulkan-драйверов **Turnip** (`GpuDriverManager.kt`, `VK_NO_PROTOTYPES`).
  * 5-проходный пайплайн: **G-Buffer + Auto Sobel Normals** → **Water SSR + Caustics** → **2D JFA SDF + 2D Radiance Cascades GI** → **Deferred GGX PBR + PixelRamp Sprite Relief & Drop Shadow + CanopyHigh + ColorMath + Dual-Screen HUD Auto-Hide** → **Dual Kawase Bloom + AgX Tonemap**.
* **`native-engine/audio/prism_audio.cpp`** — нативный NDK **AAudio** Low-Latency + lock-free SPSC ресэмплер.
* **`app/.../ui/`** — гибридный роутер ядер с переключателем на карточке игры (`⚡ NATIVE AOT ⇄ 🎛 BSNES-HD`), сенсорный стекло-геймпад (`TouchControlsOverlay.kt`, автоскрытие при подключении физического контроллера) и 2-й экран (`CompanionDashboardScreen.kt` + профили для всех 3 игр Zelda).

## Сборка

```bash
# 1. Клонирование с сабмодулем bsnes-hd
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
