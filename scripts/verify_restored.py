"""Verify the private Stage 3B integration without loading an external game."""
import hashlib
from pathlib import Path
import struct
import sys
import zipfile

ROOT = Path(__file__).resolve().parents[1]
ABI = "lib/arm64-v8a/"
ORIGINAL = {
    "libbsnes_hd_stage3b.so": "00a720aef1bfd0cfc67f3141cc3e2d1594a875724d3a19077f6630fc0810427e",
    "libfceumm_prism_stage3b.so": "7636e486368f9d4bb684b439c864f29b9c52a91f59298cf41aa233e50d82a172",
}
def check(ok, name):
    if not ok:
        raise SystemExit("FAIL: " + name)

def check_elf(name, data):
    check(data[:6] == b"\x7fELF\x02\x01" and struct.unpack_from("<H",data,18)[0]==183, name+" ARM64")
    off = struct.unpack_from("<Q",data,32)[0]
    step, count = struct.unpack_from("<HH",data,54)
    loads = 0
    for i in range(count):
        kind,flags,start,addr,_,_,_,align = struct.unpack_from("<IIQQQQQQ",data,off+i*step)
        if kind == 1:
            loads += 1
            check(align >= 16384 and (addr-start)%16384==0, name+" LOAD alignment")
    check(loads>0,name+" missing LOAD")
    if name.endswith(("_plugin.so","_stage3b.so")):
        for symbol in (b"bp_create_runtime", b"bp_destroy_runtime", b"bp_get_abi_version"):
            check(symbol+b"\0" in data, name+" "+symbol.decode())

def main(path):
    with zipfile.ZipFile(path) as z:
        check(z.testzip() is None, "corrupt APK")
        check(len(z.namelist()) == len(set(z.namelist())), "duplicate paths")
        engine = z.read(ABI+"libbitprism_engine.so")
        for name,expected in ORIGINAL.items():
            check(hashlib.sha256(z.read(ABI+name)).hexdigest()==expected,name+" differs from supplied Stage 3B APK")
            check(name.encode() in engine,name+" route")
        bs = z.read(ABI+"libbsnes_hd_stage3b.so")
        for offset, fingerprint in [(91775,"0e4ddff32fc9d1eeaae812a157dd246459b00c9e14f2f61751f661f32361e360"),
                                    (92031,"fd243c4fb27008986316ce3df29e9cfbcdc0cd52704970555a8bb76edbec3988")]:
            check(hashlib.sha256(bs[offset:offset+256]).hexdigest()==fingerprint,"SGB resource layout")
        for name in ("libbsnes_hd_plugin.so","libfceumm_prism_plugin.so","libgbaduo_plugin.so",
                     "libtriforge_plugin.so","libgbaduo_core.so","libtriforge_aot_core.so"):
            check(ABI+name in z.namelist(), name)
        for file in z.namelist():
            if file.startswith(ABI) and file.endswith(".so"):
                check_elf(file,z.read(file))
        check(b"BGTP" in z.read(ABI+"libgbaduo_core.so"),"GTA RU profile")
        check("assets/licenses/RESTORED.txt" in z.namelist(), "private notices")
        for shader in ("prism_handheld_relief.vert","prism_deferred_pbr.frag","prism_tonemap_agx.frag"):
            check(z.read("assets/shaders/"+shader+".spv")[:4]==b"\x03\x02#\x07",shader)
        check(not any(f.lower().endswith((".nes",".sfc",".smc",".gba",".gb",".gbc",".sav",".srm",".keystore")) for f in z.namelist()),"unexpected user content")
    check(len(list((ROOT/"triforge-aot/Zelda2/Code").glob("Zelda2Code.Bank*.cs")))==8, "eight program banks")
    print("PASS Restored: ARM64/16K, compatibility module identity, routes, shaders, profile and bank set")
if __name__=="__main__":
    main(sys.argv[1])
