"""Build the Apple Silicon SHUTTLE host with a macOS SDK and Clang/LLD."""
import argparse
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
import platform
import re
import shutil
import subprocess
import sys


ROOT = Path(__file__).resolve().parents[1]
REVISION = "9e78183476ededd1f14e5ae83b96f906c4d1052f"


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--build", type=Path, default=ROOT / "build")
    parser.add_argument("--sdk", type=Path, required=True)
    parser.add_argument("--clang", required=True)
    parser.add_argument("--lld", required=True)
    args = parser.parse_args()
    build = args.build.resolve()
    sdk = args.sdk.resolve()
    source = build / f"Reflourished-Darwin-{REVISION}"
    runtime = source / "runtime"
    driver = runtime / "src/translation-layer-next"
    base = runtime / "src/translation-layer"
    decoder = build / "texture2ddecoder-1.0.6/src/Texture2DDecoder"
    out = build / "macos-arm64/objects"
    out.mkdir(parents=True, exist_ok=True)
    subprocess.run([sys.executable, ROOT / "apply-window-overlays.py", source], check=True)
    for name in ("shuttle-locale.inc", "shuttle-platform.inc", "shuttle-form.inc", "consent-host.h"):
        shutil.copyfile(ROOT / name, driver / name)
    # Use the same subset as upstream's AppKit host, plus SHUTTLE's own surface and form.
    manifest = (runtime / "tools/regress/pvz2-sources.sh").read_text()
    exclude = set(re.search(r'^PVZ2_UNUSED="([^"]+)"', manifest, re.M).group(1).split())
    sources = sorted(p for p in driver.glob("husk-*.?") if p.suffix in (".c", ".m") and p.name not in exclude)
    sources.extend([runtime / "tools/pvz2-standins.c", runtime / "tools/vendor/zstd/zstddeclib.c",
                    base / "husk-tl-elf.c", base / "husk-tl-zip.c", base / "husk-tl-sound.c",
                    decoder / "astc.cpp", ROOT / "shuttle-astc.cpp", ROOT / "macos/window.m",
                    ROOT / "macos/game-inputs.m", ROOT / "macos/consent.mm",
                    ROOT / "macos/save-manager.m", ROOT / "save-profile.c"])
    flags = ["-target", "arm64-apple-macos14.0", "-isysroot", str(sdk), "-O1", "-fblocks",
             "-I", str(driver), "-I", str(base), "-I", str(decoder), "-I", str(runtime / "tools")]

    def compile_one(path):
        options = []
        if path.suffix in (".cpp", ".mm"):
            options.append("-std=c++17")
        if path.name == "husk-tl-bionic-net.c":
            options.extend(["-include", "net/if.h"])
        if path.suffix in (".m", ".mm"):
            options.append("-fobjc-arc")
        obj = out / (path.name + ".o")
        process = subprocess.run([args.clang, *flags, *options, "-c", path, "-o", obj],
                                 stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
        if process.returncode:
            sys.stderr.buffer.write(process.stdout)
        return obj, process.returncode

    with ThreadPoolExecutor(max_workers=6) as pool:
        results = list(pool.map(compile_one, sources))
    if any(code for _, code in results):
        sys.exit("The macOS host failed to compile.")
    frameworks = ("AudioToolbox", "AppKit", "Foundation", "CoreFoundation", "CoreText",
                  "CoreGraphics", "Security", "QuartzCore", "Metal", "IOSurface", "ImageIO",
                  "WebKit", "UniformTypeIdentifiers", "VideoToolbox", "CoreMedia", "CoreVideo", "Accelerate")
    target = out.parent / "ShuttleNative"
    framework_flags = [arg for name in frameworks for arg in ("-framework", name)]
    subprocess.run([args.clang, *flags, f"--ld-path={args.lld}", *(p for p, _ in results),
                    "-lz", "-lc++", "-lobjc", "-lm", "-lresolv", "-lsqlite3", *framework_flags,
                    "-Wl,-rpath,@executable_path/../Frameworks", "-Wl,-U,_husk_native_loaded_apk",
                    "-o", target], check=True)
    if sys.platform == "darwin" and platform.machine() == "arm64":
        test = out / "test_save_manager"
        subprocess.run([args.clang, *flags, f"--ld-path={args.lld}", "-fobjc-arc",
                        "-Wall", "-Wextra", "-Werror", ROOT / "macos/test_save_manager.m",
                        out / "save-profile.c.o", "-framework", "AppKit", "-framework", "Foundation",
                        "-framework", "UniformTypeIdentifiers", "-o", test], check=True)
        subprocess.run([test], check=True)
    print(target)


if __name__ == "__main__":
    main()
