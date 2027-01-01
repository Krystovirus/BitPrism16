#!/usr/bin/env python3
"""Check actual title windows/cache isolation on synthetic artwork, not retail content.
Usage: python3 scripts/test_clean_handheld_titles.py PATH_TO_HOST_TITLE_ADAPTER_SMOKE
         PATH_TO_LIBGBADUO_PLUGIN_SO PATH_TO_GBA_TITLE_FIXTURE
Requires Pillow; compile tests/stage3b/gba-title.s per docs/STAGE3B.md.
Place libgbaduo_core.so on the normal host loader path (e.g. LD_LIBRARY_PATH).
"""
import argparse, subprocess, tempfile
from pathlib import Path
from PIL import Image

def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("runner",type=Path); ap.add_argument("plugin",type=Path); ap.add_argument("fixture",type=Path)
    opt = ap.parse_args()
    base = bytearray(opt.fixture.read_bytes())
    # Only use this source tree's original three-color test program.
    if base[0xa0:0xb0] != b"BP16TITLE   BP3T":
        raise SystemExit("Compile the provided tests/stage3b/gba-title.s fixture")
    with tempfile.TemporaryDirectory() as d:
        q = Path(d)
        args = [str(opt.runner.resolve()), str(opt.plugin.resolve())]
        subprocess.run(args + [str(opt.fixture.resolve()), str(q/"fallback")], check=True)
        # A known four-byte profile selector exercises its crop coordinates on our
        # own three-band image. This is not a compatibility test of a retail game.
        base[0xac:0xb0] = b"ATHE"
        for k,extra in enumerate((b"",b"BitPrism second synthetic cartridge")):
            rom = q/f"crop-{k}.gba"
            rom.write_bytes(base+extra)
            subprocess.run(args + [str(rom), str(q/"profiled")], check=True)
        out = sorted((q/"profiled").rglob("ATHE-*.png"))
        if len(out)!=2: raise SystemExit("Two different synthetic cartridges shared a cache entry")
        expected={(0,255,0,255):5018, (255,0,0,255):5983}
        for fn in out:
            with Image.open(fn) as img:
                colors=img.convert("RGBA").getcolors()
                if img.size!=(193,57) or colors is None or {rgba:n for n,rgba in colors}!=expected:
                    raise SystemExit("Title capture did not contain exactly the local rectangular source pixels")
    print("PASS: genuine fallback, 193x57 local crop, separate cache keys; synthetic cartridges only")
if __name__=="__main__": main()
