"""Build the bundled GTA/G-Zero core offline on Windows. Requires Python 3.12+."""
import hashlib, os, re, subprocess, tarfile, tempfile
from pathlib import Path

root = Path(__file__).resolve().parents[1]
sdk = Path(os.environ.get("ANDROID_HOME") or Path(os.environ["LOCALAPPDATA"])/"Android/Sdk")
ndk = sdk/"ndk/29.0.14206865"
tools = ndk/"toolchains/llvm/prebuilt/windows-x86_64/bin"
cm = sdk/"cmake/3.31.6/bin"
archive = root/"native-engine/third_party/gbaduo/gbaduo-restored-source.tar.gz"
if hashlib.sha256(archive.read_bytes()).hexdigest() != "fbdf8ee40b7c446b250ca071626847315c1ac5d0c2454a97066de01d8f09cc40":
    raise SystemExit("Unexpected GBA Duo archive")
with tempfile.TemporaryDirectory(prefix="bpgba-") as tmp:
    with tarfile.open(archive) as tf:
        tf.extractall(tmp,filter="data")
    src = Path(tmp)/"gba-duo"
    mb = Path(tmp)/"mb"
    def run(*args):
        subprocess.run(args,cwd=src,check=True)
    opts = (src/"scripts/mgba-options.sh").read_text(encoding="utf-8").split("MGBA_OPTS=(")[1].split(")")[0].split()
    run(cm/"cmake.exe","-S","deps/mgba","-B",mb,"-G","Ninja","-DCMAKE_MAKE_PROGRAM="+str(cm/"ninja.exe"),
        *opts,"-DCMAKE_POSITION_INDEPENDENT_CODE=ON","-DCMAKE_TOOLCHAIN_FILE="+str(ndk/"build/cmake/android.toolchain.cmake"),
        "-DANDROID_ABI=arm64-v8a","-DANDROID_PLATFORM=android-26")
    run(cm/"cmake.exe","--build",mb,"--target","mgba","zlibstatic","-j","6")
    defs = re.search("DEFINES = (.*)",(mb/"build.ninja").read_text(encoding="utf-8"))[1].split()
    make = (src/"Makefile").read_text(encoding="utf-8")
    files = ["src/libretro.c","src/logo.c"]
    for var in ["CORE_SRC","MODULE_SRC"]:
        files.extend(re.search(var+r"\s*:= (.*)",make)[1].split())
    files.extend(sorted((src/"third_party/rzstd/src").glob("*.c")))
    out = root/"app/src/main/jniLibs/arm64-v8a/libgbaduo_core.so"
    out.parent.mkdir(parents=True,exist_ok=True)
    run(tools/"clang.exe","--target=aarch64-linux-android26","-O2","-std=gnu11",'-DGBADS_VERSION="1.0.1"',
        "-DGBADS_LIBRETRO",*defs,"-Ideps/mgba/include","-I"+str(mb/"include"),"-Ithird_party/rzstd/include",
        "-Ithird_party/libretro","-fPIC","-fvisibility=hidden","-Werror=implicit-function-declaration","-shared",
        "-Wl,--version-script=src/libretro.T","-Wl,--no-undefined","-Wl,--exclude-libs,ALL",
        "-Wl,-soname,libgbaduo_core.so","-Wl,-z,max-page-size=16384","-o",out,*files,mb/"libmgba.a",mb/"zlib/libz.a","-lm")
    run(tools/"llvm-strip.exe","--strip-unneeded",out)
    print(out)
