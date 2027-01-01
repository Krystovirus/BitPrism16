#!/usr/bin/env bash
# Linux x86_64 / WSL2. Run before :app:assemblePrerelease.
# Dependencies: git, cmake 3.31.x, GNU make, bash, Android NDK r29.
set -euo pipefail
root="$(cd "$(dirname "$0")/.." && pwd)"
ndk="${ANDROID_NDK_HOME:-${ANDROID_NDK_ROOT:-}}"
if [[ ! -x "$ndk/toolchains/llvm/prebuilt/linux-x86_64/bin/llvm-strip" ]]; then
    echo "Set ANDROID_NDK_HOME to an extracted Linux NDK r29, including on WSL." >&2; exit 1
fi
grep -Eq '^Pkg.Revision = 29\.0\.14206865[[:space:]]*$' "$ndk/source.properties" ||
    { echo "Expected Android NDK 29.0.14206865" >&2; exit 1; }
ndk="$(cd "$ndk" && pwd)"
bundle="$root/native-engine/third_party/gbaduo/gbaduo-clean-source.tar.gz"
expected="2f6be0abd0a11b9e5d5e1db7577b07bd24f8cf50191a46b8831f9859c6b3a3ed"
printf '%s  %s\n' "$expected" "$bundle" | sha256sum --check --status || {
    echo 'Wrong or missing sanitized GBA Duo corresponding-source archive' >&2; exit 1;
}
work="$(mktemp -d "${TMPDIR:-/tmp}/bitprism-gbaduo.XXXXXXXX")"
trap 'rm -rf -- "$work"' EXIT
tar --extract --gzip --file="$bundle" --directory="$work" --no-same-owner
cmp "$work/gba-duo/third_party/libretro/libretro.h" "$root/native-engine/third_party/gbaduo/libretro.h"
export ANDROID_NDK_HOME="$ndk"
bash "$work/BUILD-OFFLINE.sh"
tools="$ndk/toolchains/llvm/prebuilt/linux-x86_64/bin"
"$tools/llvm-readelf" -d "$work/libgbaduo_core.so" | grep 'SONAME.*libgbaduo_core.so'
"$tools/llvm-readelf" -lW "$work/libgbaduo_core.so" | awk '$1=="LOAD"{n++; if($NF!="0x4000")bad++}END{exit !(n && !bad)}'
"$tools/llvm-nm" -D --defined-only "$work/libgbaduo_core.so" | awk '$NF !~ /^retro_/{bad++} $NF=="retro_run"{ok=1} END{exit !(ok && !bad)}'
install -Dm755 "$work/libgbaduo_core.so" "$root/app/src/main/jniLibs/arm64-v8a/libgbaduo_core.so"
sha256sum "$root/app/src/main/jniLibs/arm64-v8a/libgbaduo_core.so"
