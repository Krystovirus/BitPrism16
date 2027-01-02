"""Restore pinned build inputs missing from git. Optional argument: local Stage 4 source ZIP."""
from pathlib import Path
import hashlib, shutil, sys, tempfile, urllib.request, zipfile

ROOT = Path(__file__).resolve().parents[1]
NAME = "BitPrism16-0.4.0-Stage4"
URL = "https://github.com/Krystovirus/BitPrism16/releases/download/v0.4.0-stage4/" + NAME + "-source.zip"
EXPECTED = {
  "app/src/main/jniLibs/arm64-v8a/libbsnes_hd_stage3b.so": "00a720aef1bfd0cfc67f3141cc3e2d1594a875724d3a19077f6630fc0810427e",
  "app/src/main/jniLibs/arm64-v8a/libfceumm_prism_stage3b.so": "7636e486368f9d4bb684b439c864f29b9c52a91f59298cf41aa233e50d82a172",
  "app/src/main/jniLibs/arm64-v8a/libgbaduo_core.so": "9e217bf78290f34bdd2c8e4d170c96799aefd183df8a4426568105a44fc793e7",
  "app/src/main/jniLibs/arm64-v8a/libgxwide_core.so": "000a7801e3df9c84cfddeda0dc71e5f60f0ce105151d1e823383546c08f111bb",
  "app/src/main/jniLibs/arm64-v8a/libmdcompanion.so": "2eda35c0ed34c87c50e1dc8b47622a24e58e05ba8b4767a40632aec3063a44a4",
  "app/src/main/jniLibs/arm64-v8a/libtriforge_aot_core.so": "c03408858dde595b7ac91f38a6743cecab76bca0165c9d2e9d876686d96935ec",
  "native-engine/third_party/gbaduo/gbaduo-restored-source.tar.gz": "fbdf8ee40b7c446b250ca071626847315c1ac5d0c2454a97066de01d8f09cc40",
  "native-engine/third_party/gxwide/gxwide-b7ad005.zip": "261addabe1cf155caa00f032d5d977b4459cf86e549bd1f4cc07ea7f88f8dd95"
}

def check(path, expected):
    if hashlib.sha256(path.read_bytes()).hexdigest() != expected:
        raise ValueError(f"SHA256 mismatch: {path.name}. File left untouched.")

def main():
    pending = {}
    for rel, expected in EXPECTED.items():
        dest = ROOT / rel
        if not dest.resolve().is_relative_to(ROOT):
            raise ValueError(rel)
        if dest.exists():
            check(dest, expected)
        else:
            pending[rel] = dest
    if pending:
        with tempfile.TemporaryDirectory() as work:
            archive = Path(work) / "sources.zip"
            if len(sys.argv) > 1:
                archive = Path(sys.argv[1])
            else:
                print(URL)
                with urllib.request.urlopen(URL, timeout=90) as response, archive.open('wb') as out:
                    shutil.copyfileobj(response, out)
            with zipfile.ZipFile(archive) as z:
                for rel, dest in pending.items():
                    info = z.getinfo(NAME + "/" + rel)
                    if not 0 < info.file_size < 40*1024*1024:
                        raise ValueError(rel)
                    tmp = Path(work) / dest.name
                    tmp.write_bytes(z.read(info))
                    check(tmp, EXPECTED[rel])
                for rel, dest in pending.items():
                    dest.parent.mkdir(parents=True, exist_ok=True)
                    with dest.open("xb") as f:
                        f.write((Path(work)/dest.name).read_bytes())
    print("Verified", len(EXPECTED), "Stage 4 build inputs")

if __name__ == "__main__":
    main()
