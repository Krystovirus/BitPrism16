# Stage 3B • source, rebuild and notices

Download the source archive from the **same release as the APK**. It contains
the exact application tree, Kotlin and native sources, JNI and CMake code,
preferred shader source, Triforge's C# sources, modifications, data and build
scripts. There are no separate upstream submodules to fetch to make up missing
core sources. Do not mix in older unsigned/private binaries or earlier
corresponding-source archives: they are different versions.

| Output | Corresponding inputs in this release |
| --- | --- |
| BitPrism launcher, scanner, overlay and SAF firmware importer | `app/src/main`, Gradle files and wrapper |
| Engine, JNI, shaders and handheld/Triforge adapters | `native-engine`, `plugin-sdk`, `triforge-aot` |
| gba-duo / mGBA | `native-engine/third_party/gbaduo/gbaduo-clean-source.tar.gz`, the local integration patches, `scripts/build_gbaduo_core.sh`. The archive contains the already-modified source, 11 upstream mGBA patches, preferred palette tables, generator, build recipes and notices. |
| FCEUmm | `native-engine/third_party/fceumm-clean-dac51b8.tar.gz`, adapter CMake sources/PPU patch recipe |
| bsnes-hd, clean SPC IPL and SGB core | `native-engine/third_party/bsnes-clean-source.tar.gz`, adapter CMake and PPU patch recipe, offline firmware import |
| Compatibility rules | Original contributor CSV in `docs/compatibility`, app table in `app/src/main/assets/db`, selection logic and tests |
| Credits/license text | Top-level `LICENSE`, `app/src/main/assets/licenses/` (also available in-app), this directory's `licenses/` |

The core archives contain preferred editable sources, not APKs or prebuilt
core libraries. CMake unpacks local sources and builds them. GBA Duo uses the
included build helper first. See [Stage 3B build instructions](STAGE3B.md)
and [installation precautions](STAGE3B-INSTALL.md). Use JDK 17, Android SDK
35, build-tools 36.0.0, NDK 29.0.14206865, CMake 3.31.6, .NET SDK 11.0.101
with the 11.0.1 NativeAOT packs. The wrapper selects Gradle 8.12.1. The
actual variant is `:app:assemblePrerelease`. After building compare packaged
notices: `python3 scripts/verify_release_notices.py path/to/app-prerelease.apk`.
Independent builds normally have a different signing certificate. No private
signing key is distributed.

## Unmodified frameworks and toolchains

The application-specific source and emulator sources are included locally.
Unmodified third-party platform packages are resolved by the build using
their published version coordinates, not by copying an SDK cache into the
project. They keep their individual licenses. For source inspection:

- .NET runtime 11.0.1, commit recorded by the exact NativeAOT package:
  https://github.com/dotnet/runtime/tree/d203efbcc95e6e682202de9bfe890a1bfd20a3f9
  (see `toolchains/dotnet/Microsoft.NETCore.App.versions.txt` under APK notices).
- Android NDK r29 clang/LLVM: see [source revisions and Android's patch
  list](licenses/ndk-llvm-source-revisions.md), and the accompanying exact
  NDK notices. The NDK manifest pins the Android LLVM tree at
  `5e96669f06077099aa41290cdb4c5e6fa0f59349` and llvm_android at
  `1dab3288f660d43a6cb2479107e2b54b3ab0a2a1`.
- Dependency coordinates for AndroidX, Kotlin and other JVM components:
  `app/src/main/assets/licenses/maven/MAVEN-ATTRIBUTION.txt`. AndroidX
  artifacts are in Google Maven (https://maven.google.com/); other packages
  resolve from Maven Central (https://repo.maven.apache.org/maven2/). Use the
  exact group, artifact and version for its POM or published sources JAR; BOM
  entries represent dependency metadata, not executable libraries.
- Gradle wrapper launcher is distributed under Apache-2.0; its license is
  included in the wrapper JAR as well as [here](licenses/Gradle-wrapper-Apache-2.0.txt).

The original code grant does not grant rights to ROMs, commercial firmware
or trademarks. No user's cartridges or saves are part of the build.

The Zelda II native renderer executes program bytes only from the player's
local cartridge. The eight former static program translations are excluded
from this release. The source includes the cartridge executor, executable
layout checks and synthetic regression harness.
