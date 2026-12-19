"""Build the SHUTTLE desktop host with a macOS SDK."""
import argparse
from concurrent.futures import ThreadPoolExecutor
import os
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
    parser.add_argument("--arch", choices=("arm64", "x86_64"), default="arm64")
    args = parser.parse_args()
    build = args.build.resolve()
    sdk = args.sdk.resolve()
    source = build / f"Reflourished-Darwin-{REVISION}"
    runtime = source / "runtime"
    driver = runtime / "src/translation-layer-next"
    base = runtime / "src/translation-layer"
    decoder = build / "texture2ddecoder-1.0.6/src/Texture2DDecoder"
    out = build / f"macos-{args.arch}/objects"
    out.mkdir(parents=True, exist_ok=True)
    if args.arch == "x86_64":
        scarlet = build / "ScarletNX-f5c2fa84d52f75744739c3ad8edef79217f5a42c"
        if sys.platform == "darwin" and platform.machine() == "x86_64":
            subprocess.run(["bash", ROOT / "macos/tests/test_intel_translation.sh", scarlet], check=True)
    subprocess.run([sys.executable, ROOT / "apply-window-overlays.py", source], check=True)
    subprocess.run([sys.executable, ROOT / "prepare_content.py", driver], check=True)
    for name in ("shuttle-locale.inc", "shuttle-platform.inc", "shuttle-form.inc", "consent-host.h"):
        shutil.copyfile(ROOT / name, driver / name)
    # Use the same subset as upstream's AppKit host, plus SHUTTLE's own surface and form.
    manifest = (runtime / "tools/regress/pvz2-sources.sh").read_text()
    exclude = set(re.search(r'^PVZ2_UNUSED="([^"]+)"', manifest, re.M).group(1).split())
    sources = sorted(p for p in driver.glob("husk-*.?") if p.suffix in (".c", ".m") and p.name not in exclude)
    if args.arch == "arm64":
        sources.append(driver / "yyjson.c")
    sources.extend([runtime / "tools/pvz2-standins.c", runtime / "tools/vendor/zstd/zstddeclib.c",
                    base / "husk-tl-elf.c", base / "husk-tl-zip.c", base / "husk-tl-sound.c",
                    decoder / "astc.cpp", ROOT / "shuttle-astc.cpp", ROOT / "macos/window.m",
                    ROOT / "macos/crash-report.c", ROOT / "shuttle-session.c",
                    ROOT / "macos/app-icon.m", ROOT / "macos/game-inputs.m", ROOT / "macos/launcher.m", ROOT / "macos/consent.mm",
                    ROOT / "macos/save-manager.m", ROOT / "save-profile.c"])
    flags = ["-target", f"{args.arch}-apple-macos14.0", "-isysroot", str(sdk), "-O1", "-fblocks",
             "-I", str(driver), "-I", str(base), "-I", str(decoder), "-I", str(runtime / "tools")]
    test_autoplay = os.getenv("SHUTTLE_TEST_AUTOPLAY") == "1"
    if test_autoplay:
        flags.append("-DSHUTTLE_TEST_AUTOPLAY=1")
        print("SHUTTLE test autoplay hook enabled")
    if args.arch == "x86_64":
        x64 = runtime / "win/x64"
        if os.getenv("SHUTTLE_AOT_PRODUCER") == "1":
            flags.append("-DSHUTTLE_AOT_PRODUCER=1")
        apk = os.getenv("SHUTTLE_APK", build / "release-inputs/shuttle.apk")
        subprocess.run([sys.executable, ROOT / "aot_indirect_targets.py", "--apk", apk, "--out", out], check=True)
        crypto = Path(subprocess.check_output(["brew", "--prefix", "openssl@3"], text=True).strip())
        subprocess.run([sys.executable, ROOT / "aot_contract.py", "macOS-x86_64", "--header",
                        out / "aot-format.h"], check=True)
        sources.append(ROOT / "shuttle-aot.c")
        flags.extend(["-I", str(out), "-I", str(crypto / "include")])
        sources.extend([x64 / "husk-tl-x64.c", ROOT / "macos/intel-calls.c", ROOT / "macos/intel-calls.S"])
        flags.extend(["-I", str(scarlet / "src"), "-I", str(x64), "-I", str(ROOT / "macos")])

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

    crash_test = out / "test_crash_report"
    subprocess.run([args.clang, *flags, "-Wall", "-Wextra", "-Werror",
                    ROOT / "macos/test_crash_report.c", ROOT / "macos/crash-report.c",
                    "-o", crash_test], check=True)
    if sys.platform == "darwin" and platform.machine() == args.arch:
        subprocess.run([crash_test], check=True)
        core_test = out / "test_core_init"
        subprocess.run([args.clang, *flags, "-Wall", "-Wextra", "-Werror",
                        ROOT / "macos/test_core_init.c", "-o", core_test], check=True)
        subprocess.run([core_test], check=True)

    with ThreadPoolExecutor(max_workers=6) as pool:
        results = list(pool.map(compile_one, sources))
    if any(code for _, code in results):
        sys.exit("The macOS host failed to compile.")
    frameworks = ("AudioToolbox", "AppKit", "Foundation", "CoreFoundation", "CoreText",
                  "CoreGraphics", "Security", "QuartzCore", "Metal", "IOSurface", "ImageIO",
                  "WebKit", "UniformTypeIdentifiers", "VideoToolbox", "CoreMedia", "CoreVideo", "Accelerate")
    target = out.parent / "ShuttleNative"
    framework_flags = [arg for name in frameworks for arg in ("-framework", name)]
    if sys.platform == "darwin" and platform.machine() == args.arch:
        test = out / "test_app_icon"
        subprocess.run([args.clang, *flags, f"--ld-path={args.lld}", "-fobjc-arc",
                        "-Wall", "-Wextra", "-Werror", ROOT / "macos/test_app_icon.m",
                        out / "husk-tl-zip.c.o", "-lz", "-framework", "AppKit", "-framework", "Foundation",
                        "-o", test], check=True)
        subprocess.run([test], check=True)
    if args.arch == "x86_64":
        cmake = out.parent / "link"
        subprocess.run(["cmake", "-S", ROOT / "macos/intel", "-B", cmake, "-G", "Ninja",
                        "-DCMAKE_BUILD_TYPE=Release", "-DCMAKE_OSX_ARCHITECTURES=x86_64",
                        "-DCMAKE_OSX_DEPLOYMENT_TARGET=14.0", f"-DCMAKE_OSX_SYSROOT={sdk}",
                        f"-DSHUTTLE_SCARLET={scarlet}", f"-DSHUTTLE_OUTPUT={target.parent}",
                        f"-DSHUTTLE_CRYPTO={crypto / 'lib/libcrypto.a'}",
                        "-DSHUTTLE_OBJECTS=" + ";".join(str(p) for p, _ in results),
                        "-DSHUTTLE_FRAMEWORKS=" + ";".join(frameworks)], check=True)
        subprocess.run(["cmake", "--build", cmake, "--target", "ShuttleNative", "--parallel", "4"], check=True)
        print(target)
        return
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
