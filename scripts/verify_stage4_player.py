"""Verify the shipped player ABI against the original APK without executing either."""
import hashlib, re, struct, sys, zipfile
from pathlib import Path
LIB = "lib/arm64-v8a/libmdcompanion.so"
SO = "2eda35c0ed34c87c50e1dc8b47622a24e58e05ba8b4767a40632aec3063a44a4"
APK = "3fbb3eda344d6b4e8d360a624f076bc744e1d91fefd743d495b56570a54a5812"

def signatures(d):
    def u32(p): return struct.unpack_from("<I", d, p)[0]
    def u16(p): return struct.unpack_from("<H", d, p)[0]
    def string(n):
        pos = u32(u32(60) + 4*n)
        while d[pos] & 128: pos += 1
        return d[pos+1:d.index(b"\0", pos+1)]
    def typename(n): return string(u32(u32(68)+4*n))
    result=set()
    for pos in range(u32(92), u32(92)+8*u32(88), 8):
        if typename(u16(pos)) != b"Lapp/mdcompanion/host/Native;": continue
        proto = u32(76)+12*u16(pos+2)
        arg = u32(proto+8)
        args = b"".join(typename(u16(arg+4+2*i)) for i in range(u32(arg))) if arg else b""
        name=string(u32(pos+4))
        if not name.startswith((b"lambda",b"-",b"$",b"<")):
            result.add(name+b"("+args+b")"+typename(u32(proto+4)))
    return result

def methods(z):
    return set().union(*(signatures(z.read(f)) for f in z.namelist() if re.fullmatch(r"classes\d*\.dex",f)))

with zipfile.ZipFile(sys.argv[1]) as z:
    data = z.read(LIB)
    assert hashlib.sha256(data).hexdigest() == SO
    assert b"app/mdcompanion/host/Native\0" in data
    assert data[:5] == b"\x7fELF\x02" and struct.unpack_from("<H",data,18)[0]==183
    off=struct.unpack_from("<Q",data,32)[0]
    size,count=struct.unpack_from("<HH",data,54)
    for p in range(off,off+size*count,size):
        kind,flags=struct.unpack_from("<II",data,p)
        if kind==1:
            assert flags&3!=3 and struct.unpack_from("<Q",data,p+48)[0]>=16384
    keys=z.read("assets/db/md_player_072.txt").decode().splitlines()
    assert len(set(keys))==len(keys)==181 and all(re.fullmatch("[0-9a-f]{40}",k) for k in keys)
    found=methods(z)
    assert b"opened([BI)V" in found and b"begin([B[B[B[B[B[FI)V" in found
    if len(sys.argv)>2:
        original=Path(sys.argv[2])
        assert hashlib.sha256(original.read_bytes()).hexdigest()==APK
        with zipfile.ZipFile(original) as o:
            assert o.read(LIB)==data
            expected=methods(o)
            assert expected==found,(expected-found,found-expected)
        print("PASS original player DEX bridge identical method descriptors:",len(found))
    print("PASS MD Companion 0.72 ARM64 16K, pinned binary, 181 cartridge IDs")
