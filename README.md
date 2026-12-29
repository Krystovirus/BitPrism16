# BitPrism16 — RETRO TO ULTRA (MVP Stage 1)

Гибридный Android-лаунчер и Vulkan 1.1 движок визуального HD-2D / PBR ремастеринга для NES/SNES с поддержкой двухэкранных портативных консолей (**Retroid Pocket Duo**, **AYN Thor** и аналоги).

## Архитектурные модули MVP Stage 1

* **`plugin-sdk/include/bitprism_runtime.h` (C ABI v2)** — единый кроссплатформенный контракт (`IRuntime`, `LayeredVideoFrame`, `MemoryDomain`, `exportSaveData/importSaveData`) для эмуляторных ядер (`bsnes-hd`, `Mesen`) и нативных портов (`.so` в `nativeLibraryDir` с `useLegacyPackaging = true` под Android 10+ SELinux `W^X`).
* **`native-engine/cores/ppu_tap/prism_ppu_tap.h` & `mesen_ppu_tap.h`** — **исправленный Z-Priority + Color Math PPU-тап**:
  * Режет SNES Mode 1 не по сырым `BG1..BG4`, а по семантическим полосам глубины (`BackdropFar`, `WorldLow`, `MainSprites`, `CanopyHigh` для крон/арок `BG1/BG2 priority=1` поверх спрайтов, `ColorMathSubscreen` с `Alpha / Additive / SubtractiveHalf`, `HudOverlay`).
  * Учитывает NES `OAM attr bit 5` (спрайты за фоном) и сканлайновый HUD-сплит.
* **`native-engine/render/` (Vulkan 1.1 Compositor + 11 SPIR-V шейдеров)**:
  * Динамическая загрузка `libvulkan.so` (`VK_NO_PROTOTYPES`) с точкой подключения кастомных драйверов **Turnip** (`GpuDriverManager.kt`).
  * 5-проходный рендер-граф: **Pass 1** (G-Buffer + Sobel auto-normals) → **Pass 2** (feedback-loop-free отражающая вода с каустикой и sprite SSR) → **Pass 3** (2D JFA SDF + 2D Radiance Cascades compute GI) → **Pass 4** (Deferred GGX PBR + **процедурные PixelRamp-фаски и Layer-Z падающая тень на спрайтах** + `CanopyHigh` + `ColorMath` + автоскрытие `HUD` на 2-м экране) → **Pass 5** (Dual Kawase Bloom + **AgX** тонмаппинг для `Pure` / `Balanced` / `Prism Ultra`).
* **`native-engine/pack/prism_pack_loader.h`** — бинарный `BPPK` v1 индекс (`mmap` / `MapViewOfFile`, `O(1)` open-addressing поиск `TileAtlasEntry`).
* **`native-engine/audio/prism_audio.cpp`** — нативный NDK **AAudio** Low-Latency + lock-free SPSC ресэмплер (`32040 Hz` → нативная частота устройства).
* **`app/.../scanner/RomIdentifier.kt`** — исправленный 3-уровневый определитель ROM-ов с поддержкой **`CHR-RAM`** и русских `PRG-ROM` переводов (`isModOrTranslation = true`, чтобы русификаторы не подменялись английской нативкой).
* **`app/.../dualscreen/`** — интерактивный `CompanionDashboardScreen` на втором дисплее через `DisplayManager` + `Presentation` с `FLAG_NOT_FOCUSABLE` и опросом `WRAM` на 20 Гц + `safe_write_guard`.

## Сборка и проверка

```bash
# 1. Хост-тесты ABI v2, Z-Priority PPU Tap и BPPK индекса (Linux)
g++ -std=c++20 -O2 -fPIC -shared -Iplugin-sdk/include -Inative-engine \
  native-engine/cores/test_plugin/test_prism_plugin.cpp -o /tmp/libtest_prism_plugin.so
g++ -std=c++20 -O2 -Iplugin-sdk/include -Inative-engine \
  native-engine/tests/host_smoke_test.cpp native-engine/router/runtime_router.cpp -ldl -o /tmp/host_smoke_test
g++ -std=c++20 -O2 -Iplugin-sdk/include -Inative-engine \
  native-engine/tests/pack_index_test.cpp -o /tmp/pack_index_test
/tmp/host_smoke_test /tmp/libtest_prism_plugin.so && /tmp/pack_index_test

# 2. Сборка Android APK (arm64-v8a)
./gradlew :app:assembleDebug
```
