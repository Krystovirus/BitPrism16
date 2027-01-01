#!/usr/bin/env python3
"""Compare the release APK with the exact notice-bearing source used for the build."""
from pathlib import Path
import argparse, hashlib, zipfile

def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("apk", type=Path)
    parser.add_argument("--root", type=Path, default=Path(__file__).resolve().parents[1])
    args = parser.parse_args()
    base = args.root / "app/src/main/assets/licenses"
    def digest(b): return hashlib.sha256(b).hexdigest()
    wanted = {p.relative_to(base).as_posix():digest(p.read_bytes()) for p in base.rglob("*") if p.is_file()}
    required = ("00-INDEX.txt", "bitprism/COPYING-GPL-3.0.txt", "gbaduo/SOURCES.txt",
                "bsnes/COPYING-GPL-3.0.txt", "fceumm/COPYING-GPL-2.0.txt", "triforge/NOTICE-Zelda1.txt",
                "maven/GUAVA-NOTICE.txt", "maven/MAVEN-ATTRIBUTION.txt",
                "toolchains/dotnet/THIRD-PARTY-NOTICES.TXT", "toolchains/ndk/NOTICE.toolchain")
    for f in required:
        if f not in wanted: raise SystemExit(f"missing in source: {f}")
    if wanted[required[1]] != digest((args.root / "LICENSE").read_bytes()): raise SystemExit("GPL text mismatch")
    with zipfile.ZipFile(args.apk) as z:
        prefix = "assets/licenses/"
        entries = [n for n in z.namelist() if n.startswith(prefix) and not n.endswith("/")]
        if len(entries) != len(set(entries)): raise SystemExit("duplicate notice ZIP entry")
        found = {n[len(prefix):]:digest(z.read(n)) for n in entries}
    for path in sorted(wanted.keys() | found.keys()):
        if wanted.get(path) != found.get(path): raise SystemExit(f"missing, extra, or nonidentical: {path}")
    print(f"PASS: {len(wanted)} notice files byte-identical between source and APK")
if __name__ == "__main__": main()
