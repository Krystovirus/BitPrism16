#!/usr/bin/env bash
# GPL-3.0-only. Test only original generated pixels; no retail ROM needed.
# Usage: bash tests/stage3b/run-gz-raster-regression.sh <public d17be905 handheld tar> <candidate handheld tar>
set -euo pipefail
repo=$(cd "$(dirname "$0")/../.." && pwd)
base=$(realpath "${1:?Original Stage 3B handheld source archive}")
updated=$(realpath "${2:?Updated handheld source archive}")
work=$(mktemp -d)
trap 'rm -rf -- "$work"' EXIT
mkdir "$work/baseline" "$work/candidate" "$work/saves"
tar xzf "$base" -C "$work/baseline" --no-same-owner
tar xzf "$updated" -C "$work/candidate" --no-same-owner
python3 "$repo/tests/stage3b/make-gz-raster-fixture.py" "$work/test.gbc"
make -C "$work/baseline/gba-duo" -j"${JOBS:-4}" -f Makefile.libretro platform=unix
make -C "$work/candidate/gba-duo" -j"${JOBS:-4}" -f Makefile.libretro platform=unix
cp "$work/candidate/gba-duo/gba_ds_libretro.so" "$work/production.so"
# Compile one separate temporary host binary with this test-only ROM identity.
# The production archive and its exact ROM whitelist remain unchanged.
python3 - "$work/candidate/gba-duo/src/emu.c" "$work/test.gbc" <<'PY'
import pathlib,sys,hashlib,zlib
p=pathlib.Path(sys.argv[1]); rom=pathlib.Path(sys.argv[2]).read_bytes(); s=p.read_text()
old='0x04,0x07,0xa3,0xfc,0x4c,0x8c,0x67,0x11,0xcd,0xe8,\n\t\t0xfe,0x9d,0x07,0x86,0x0d,0xc3,0xef,0x07,0x5f,0x5e'
assert s.count(old)==1 and s.count('0x2F813033u')==1 and s.count('e->core->romSize(e->core)!=262144')==1
s=s.replace(old,','.join(f'0x{x:02x}' for x in hashlib.sha1(rom).digest())).replace('0x2F813033u',f'0x{zlib.crc32(rom):08x}u').replace('e->core->romSize(e->core)!=262144',f'e->core->romSize(e->core)!={len(rom)}')
p.write_text(s)
PY
make -C "$work/candidate/gba-duo" -j"${JOBS:-4}" -f Makefile.libretro platform=unix
cc -O2 -Wall -I "$work/candidate/gba-duo/third_party/libretro" "$repo/tests/stage3b/gz-raster-probe.c" -ldl -o "$work/probe"
for wide in 0 1; do
  "$work/probe" "$work/baseline/gba-duo/gba_ds_libretro.so" "$work/production.so" "$work/candidate/gba-duo/gba_ds_libretro.so" "$work/test.gbc" "$work/saves" "$wide"
done
