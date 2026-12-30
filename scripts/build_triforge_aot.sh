#!/usr/bin/env bash
set -euo pipefail

REPO_ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
PROJ="$REPO_ROOT/triforge-aot/Triforge.BitPrismAot.csproj"
PUB_DIR="$REPO_ROOT/triforge-aot/bin/publish-android-arm64"
JNI_DIR="$REPO_ROOT/app/src/main/jniLibs/arm64-v8a"

if [[ -z "${ANDROID_NDK_HOME:-}" ]]; then
  SDK_ROOT="${ANDROID_HOME:-${ANDROID_SDK_ROOT:-$HOME/Android/Sdk}}"
  ANDROID_NDK_HOME="$(ls -d "$SDK_ROOT"/ndk/* 2>/dev/null | sort -V | tail -n 1 || true)"
fi

if [[ -z "${ANDROID_NDK_HOME:-}" || ! -d "$ANDROID_NDK_HOME" ]]; then
  echo "ERROR: ANDROID_NDK_HOME not found" >&2
  exit 1
fi

HOST_TAG="linux-x86_64"
if [[ "$(uname -s)" == "Darwin" ]]; then
  HOST_TAG="darwin-x86_64"
fi

NDK_BIN="$ANDROID_NDK_HOME/toolchains/llvm/prebuilt/$HOST_TAG/bin"
SYSROOT="$ANDROID_NDK_HOME/toolchains/llvm/prebuilt/$HOST_TAG/sysroot"
export PATH="$NDK_BIN:$PATH"

DOTNET_VER="$(dotnet --version)"
TFM="net${DOTNET_VER%%.*}.0"
echo "Building Triforge NativeAOT core with dotnet $DOTNET_VER ($TFM) -> linux-bionic-arm64"
echo "Using clang: $(command -v aarch64-linux-android24-clang) | llvm-objcopy: $(command -v llvm-objcopy)"

dotnet publish "$PROJ" -c Release -r linux-bionic-arm64 \
  -p:BitPrismTargetFramework="$TFM" \
  -p:CppCompilerAndLinker=aarch64-linux-android24-clang \
  -p:ObjCopyName=llvm-objcopy \
  -p:SysRoot="$SYSROOT" \
  -o "$PUB_DIR"

if [[ -f "$PUB_DIR/libtriforge_aot_core.so" ]]; then
  BUILT_SO="$PUB_DIR/libtriforge_aot_core.so"
elif [[ -f "$PUB_DIR/triforge_aot_core.so" ]]; then
  BUILT_SO="$PUB_DIR/triforge_aot_core.so"
else
  echo "ERROR: NativeAOT output .so not found in $PUB_DIR" >&2
  ls -la "$PUB_DIR" >&2 || true
  exit 1
fi

mkdir -p "$JNI_DIR"
cp -f "$BUILT_SO" "$JNI_DIR/libtriforge_aot_core.so"
ls -lh "$JNI_DIR/libtriforge_aot_core.so"
