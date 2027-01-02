"""Inspect the real ARM64 payload and check it against the Stage 3C source bundle."""
import sys, zipfile, tarfile, re, hashlib, csv, io
from pathlib import Path
import verify_restored
root=Path(__file__).resolve().parents[1]
def check(cond,message):
    if not cond: raise SystemExit("FAIL "+message)
def verify(apk):
    verify_restored.main(apk)
    bundle=root/"native-engine/third_party/gbaduo/gbaduo-restored-source.tar.gz"
    digest=hashlib.sha256(bundle.read_bytes()).hexdigest()
    for name in ("build_gbaduo_windows.py","build_gbaduo_core.sh"):
        check(digest in (root/"scripts"/name).read_text(encoding="utf-8"),"source pin in "+name)
    with zipfile.ZipFile(apk) as z,tarfile.open(bundle) as t:
        check(z.testzip() is None,"zip crc")
        names=t.getnames()
        check(not any(n.lower().endswith((".gb",".gbc",".gba",".sav",".srm",".jks",".keystore")) for n in names),"source inventory")
        src=t.extractfile("gba-duo/src/profiles.c").read().decode()
        array=src.split("static const MapProfile profiles[] = {",1)[1].split("\n};",1)[0]
        titles=set(title for title in re.findall(r'^\s*\.title\s*=\s*"([^"]+)"',array,re.M) if 'test' not in title.lower())
        core=z.read("lib/arm64-v8a/libgbaduo_core.so")
        plugin=z.read("lib/arm64-v8a/libgbaduo_plugin.so")
        bridge=z.read("lib/arm64-v8a/libbitprism_engine.so")
        for sym in (b'retro_bp_planes_v1',b'retro_bp_enable_tap',b'retro_serialize',b'retro_unserialize',b'retro_gbads_companion_kind'):
            check(sym in core and sym in plugin,str(sym))
        # Short literal comparisons can be lowered to ARM instructions.
        # Check option keys on the sending side of each boundary.
        dex=b"".join(z.read(f) for f in z.namelist() if f.endswith(".dex"))
        for key in (b'duo_tap',b'duo_water',b'nativeDuoStatus',b'Prism Command Deck'):
            check(key in dex,str(key))
        for sym in (b'duo_layers',b'duo_water',b'NativeEngine_nativeDuoStatus',b'duo-slot-ok'):
            check(sym in bridge,str(sym))
        check(len(titles)>=151 and all(x.encode() in core for x in titles),"profile titles")
        rows=list(csv.DictReader(io.StringIO(z.read("assets/db/duo_wide_compatibility.csv").decode("utf-8-sig"))))
        check(len(rows)==122,"wide list")
        print("PASS Stage 3C: %d named game profiles, %d Wide entries, PPU/state API, source pins"%(len(titles),len(rows)))
if __name__=="__main__": verify(sys.argv[1])
