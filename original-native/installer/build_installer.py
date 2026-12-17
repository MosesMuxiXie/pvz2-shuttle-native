"""Build a Windows x64 or ARM64 installer for SHUTTLE 26.11.1."""
import argparse
import base64
import hashlib
import os
from pathlib import Path
import re
import shutil
import subprocess
import tempfile
from zipfile import ZipFile

from launcher_page import launcher_page
from inputs import APK, OBB, LEGACY_OBBS, SHUTTLE_CORE, check_file, verify, write_obb_delta
from r10_runtime import R10_RELEASE_TAG, R10Error
from aot_contract import stage_bundle


INSTALLER = Path(__file__).resolve().parent
ROOT = INSTALLER.parent
UPSTREAM = "Reflourished-Darwin-9e78183476ededd1f14e5ae83b96f906c4d1052f"
ANGLE_INPUT = {
    "x64": (6126796, "70c70abca8a3917a5f7d865f4ffa1388b276c9c9d58d156187ba60a7450f75cc"),
    "arm64": (7329801, "1cba84b7791f9c00a3765705b5078ee26ae7a3eadba4afe7c08f4aa031049aad"),
}
ANGLE_REVISION = "97d96dab705cf5b856885d42d736e2cd1881a63e"
ANGLE_DLLS = ("libEGL.dll", "libGLESv2.dll")
ANGLE_LICENSE = "LICENSE-ANGLE.txt"
CONSENT_BUILD = ROOT / "consent-ui"
# Microsoft.EdgeWebView2Runtime 158.0.4370.61 standalone installers.
WEBVIEW2_INPUT = {
    "x64": (294666976, "e5b687c6ac28691e4d367f2f697e702f387cac7d41c3eacb28a81af1661ad81b"),
    "arm64": (283170568, "631ed85e0ef396812afb4e3f02bf9513ae50b483c1584a2c7ace0cd4230799ff"),
}
# Microsoft Evergreen Bootstrapper, shared by x64 and ARM64.
WEBVIEW2_BOOTSTRAP = ("MicrosoftEdgeWebview2Setup.exe", 1993952,
                      "aa0d34bc63ae42c4f6164c2ee6ecfdf573004a2d073234ef23394a8d8ada2577")
GITHUB_ASSET_LIMIT = 2 ** 31
OBB_DIRECTORY = Path("game-data/sdcard/Android/obb/com.ea.game.pvz2_shu")
# These libraries are part of Windows 10 and 11. The ANGLE backend loads
# d3d11 and d3dcompiler_47 dynamically from Windows on these systems.
WINDOWS_DLLS = frozenset({
    "advapi32.dll", "bcrypt.dll", "comdlg32.dll", "crypt32.dll", "d3d11.dll", "d3dcompiler_47.dll",
    "dxgi.dll", "gdi32.dll", "kernel32.dll", "ntdll.dll", "ole32.dll", "psapi.dll",
    "shell32.dll", "shlwapi.dll", "ucrtbase.dll", "user32.dll", "winhttp.dll", "winmm.dll",
    "ws2_32.dll",
})
RUNTIME_LICENSES = {
    "libc++.dll": "libc++",
    "libffi-8.dll": "libffi",
    "libiconv-2.dll": "libiconv",
    "libllvm-23.dll": "llvm-libs",
    "libwinpthread-1.dll": "libwinpthread",
    "libxml2-16.dll": "libxml2",
    "libzstd.dll": "zstd",
    "zlib1.dll": "zlib",
}


def coff_info(readobj, path, *options):
    result = subprocess.run([readobj, *options, path], check=True,
                            stdout=subprocess.PIPE, encoding="utf-8", errors="replace")
    return result.stdout


def runtime_dependencies(readobj, entry_points, runtime, arch="x64"):
    """Validate every payload binary and resolve its non-system PE imports recursively."""
    machine = {"x64": "AMD64", "arm64": "ARM64"}[arch]
    roots = {path.name.lower(): path for path in entry_points}
    runtime_files = {path.name.lower(): path for path in runtime.glob("*.dll")}
    dependencies = {}
    scanned = set()
    remaining = list(entry_points)
    while remaining:
        binary = remaining.pop()
        if binary in scanned:
            continue
        scanned.add(binary)
        info = coff_info(readobj, binary, "--file-headers", "--coff-imports")
        if f"Machine: IMAGE_FILE_MACHINE_{machine} (" not in info:
            raise ValueError(f"{binary.name}: expected a Windows {arch} binary")
        for name in re.findall(r"^  Name: ([^\r\n]+\.dll)$", info, re.MULTILINE | re.IGNORECASE):
            key = name.lower()
            if key in roots or key in WINDOWS_DLLS or key.startswith(("api-ms-win-", "ext-ms-win-")):
                continue
            if key not in runtime_files:
                raise ValueError(f"{binary.name}: missing runtime DLL {name} in {runtime}")
            dependencies[key] = runtime_files[key]
            remaining.append(runtime_files[key])
    return [dependencies[key] for key in sorted(dependencies)]


def stage_angle(cache, stage, arch):
    archive = cache / f"angle-{arch}-2026-11-08.zip"
    license_path = cache / ANGLE_LICENSE
    check_file(archive, *ANGLE_INPUT[arch])
    check_file(license_path, 1643, "bf4da21bd20bcfb5b60b7ecc67fa864a79be049e21d6178076887f178dd6c71a")
    with ZipFile(archive) as bundle:
        revision = bundle.read(f"angle-{arch}/commit.txt").decode("ascii").strip()
        if revision != ANGLE_REVISION:
            raise ValueError(f"{archive.name}: unexpected ANGLE revision {revision}")
        for name in ANGLE_DLLS:
            with bundle.open(f"angle-{arch}/bin/{name}") as source, (stage / name).open("wb") as dest:
                shutil.copyfileobj(source, dest)
    return license_path


def stage_payload(args, stage):
    build = args.build
    tools = args.clang64 / "bin"
    upstream = build / UPSTREAM
    launcher = stage / "ShuttleNative.exe"
    host = stage / "shuttle-window.exe"
    consent = stage / "shuttle-consent.dll"
    arm = args.arch == "arm64"
    binaries = build / ("win-arm64" if arm else "bin")
    host_source = args.aot_host if args.aot_host else binaries / host.name
    shutil.copyfile(host_source, host)
    shutil.copyfile(args.consent_dll, consent)
    if arm:
        toolchain = Path(os.getenv("LLVM_MINGW", binaries / "llvm-mingw-20261020-ucrt-x86_64"))
        tools = toolchain / "bin"
        compiler = tools / "aarch64-w64-mingw32-clang.exe"
    else:
        compiler = tools / "clang.exe"
    resource = stage.parent / "launcher-settings.o"
    windres = tools / ("aarch64-w64-mingw32-windres.exe" if arm else "windres.exe")
    subprocess.run([windres, "-I", INSTALLER, "-i", INSTALLER / "settings.rc", "-O", "coff",
                    "-o", resource], check=True)
    edition_flags = [] if args.host_only or args.offline else ["-DSHUTTLE_DEVELOPMENT_BUILD"]
    if args.aot_manifest:
        if arm or args.release_tag != R10_RELEASE_TAG:
            raise R10Error("AOT components require the r10 x64 runtime")
        stage_bundle(args.aot_manifest, stage / "game-data" / "aot", "Windows-x64", host)
        edition_flags.append("-DSHUTTLE_REQUIRE_AOT")
    elif not arm and (args.offline or args.host_only) and args.release_tag == R10_RELEASE_TAG:
        raise R10Error("r10 Windows x64 installers require --aot-manifest")
    edition_flags.append(f'-DSHUTTLE_RELEASE_TAG=L"{args.release_tag}"')
    if not args.host_only:
        edition_flags.append("-DSHUTTLE_BUNDLED_GAME_DATA")
    subprocess.run([compiler, "-std=c11", "-O2", "-Wall", "-Wextra", "-Werror", *edition_flags,
                    "-municode", "-mwindows", INSTALLER / "launch.c", INSTALLER / "settings.c",
                    resource, INSTALLER / "saves.c",
                    INSTALLER.parent / "save-profile.c",
                    "-o", launcher, "-lcomdlg32", "-lshell32", "-lgdi32"], check=True)
    angle_license = stage_angle(build / "installer-deps", stage, args.arch)
    readobj = tools / "llvm-readobj.exe"
    runtime = runtime_dependencies(readobj, [host, launcher, consent, *(stage / name for name in ANGLE_DLLS)],
                                   binaries if arm else tools, args.arch)
    if "Name: shuttle_launcher" not in coff_info(readobj, consent, "--coff-exports"):
        raise ValueError("Rebuild shuttle-consent.dll with the Windows launcher export")
    print(f"Windows {args.arch} additional DLLs:", ", ".join(path.name for path in runtime), flush=True)

    licenses = stage / "licenses"
    licenses.mkdir()
    if arm:
        shutil.copyfile(toolchain / "LICENSE.TXT", licenses / "LLVM-MinGW.txt")
        notices = toolchain / "aarch64-w64-mingw32/share/mingw32"
        for name in ("COPYING", "COPYING.MinGW-w64.txt", "COPYING.MinGW-w64-runtime.txt", "COPYING.winpthreads.txt"):
            shutil.copyfile(notices / name, licenses / name)
    for path in runtime:
        package = RUNTIME_LICENSES.get(path.name.lower())
        if not package:
            raise ValueError(f"Missing MSYS2 license mapping for {path.name}")
        shutil.copyfile(path, stage / path.name)
        shutil.copytree(args.clang64 / "share" / "licenses" / package, licenses / package)
    shutil.copyfile(angle_license, licenses / ANGLE_LICENSE)
    notices = [
        (upstream / "LICENSE", "Reflourished-Darwin-GPL.txt"),
        (build / "zlib" / "zlib-1.3.1" / "LICENSE", "zlib-1.3.1.txt"),
        (upstream / "runtime" / "win" / "licenses" / "zstd.txt", "zstd-decoder.txt"),
        (build / "libwebp-1.6.0" / "COPYING", "libwebp-license.txt"),
        (build / "libwebp-1.6.0" / "PATENTS", "libwebp-patents.txt"),
        (INSTALLER / "texture2ddecoder-notices.txt", "texture2ddecoder-notices.txt"),
        (CONSENT_BUILD / "deps" / "webview2-sdk" / "LICENSE.txt", "WebView2-SDK-LICENSE.txt"),
        (CONSENT_BUILD / "deps" / "webview2-sdk" / "NOTICE.txt", "WebView2-SDK-NOTICE.txt"),
        (INSTALLER / "THIRD-PARTY.txt", "THIRD-PARTY.txt"),
    ]
    if not arm:
        notices.extend([
            (args.clang64 / "share/licenses/openssl/LICENSE", "OpenSSL.txt"),
            (build / "ScarletNX-f5c2fa84d52f75744739c3ad8edef79217f5a42c/LICENSE", "ScarletNX-GPL-3.0.txt"),
            (build / "libdeflate-1.26/COPYING", "libdeflate.txt"),
            (build / "yyjson-0.13.0/LICENSE", "yyjson.txt"),
        ])
    for source, name in notices:
        shutil.copyfile(source, licenses / name)
    page = launcher_page()
    launcher_index = stage / "launcher-ui" / "index.html"
    launcher_index.parent.mkdir()
    if args.host_only:
        write_obb_delta(args.upgrade_obb or build / "release-inputs" / OBB[0],
                        stage.parent / "obb-460.9.delta")
        subprocess.run([compiler, "-std=c11", "-O2", "-Wall", "-Wextra", "-Werror",
                        "-municode", INSTALLER / "upgrade-obb.c",
                        "-o", stage.parent / "upgrade-obb.exe"], check=True)
        launcher_index.write_text(page, encoding="utf-8")
        shutil.copyfile(INSTALLER / "PUBLIC-INSTALLER.txt", stage / "README.txt")
        return
    if args.offline:
        notes = "OFFLINE-COMPLETE.txt" if args.bundle_webview2 else "OFFLINE-INSTALLER.txt"
    else:
        notes = "DEVELOPMENT-BUILD-ARM64.txt" if arm else "DEVELOPMENT-BUILD.txt"
    shutil.copyfile(INSTALLER / notes, stage / "README.txt")

    print("Staging and verifying the SHUTTLE 26.11.1 APK and main.460 OBB.", flush=True)
    apk = stage / "shuttle.apk"
    obb = stage / OBB_DIRECTORY / OBB[0]
    obb.parent.mkdir(parents=True)
    shutil.copyfile(args.apk, apk)
    shutil.copyfile(args.obb, obb)
    verify(apk, obb)
    with ZipFile(apk) as archive:
        member = archive.getinfo("res/drawable-xxhdpi-v4/bg_home.jpg")
        if member.file_size > 1024 * 1024:
            raise ValueError("Launcher background exceeds 1 MiB")
        image = base64.b64encode(archive.read(member)).decode("ascii")
    background = f"<style>:root{{--game-background:url(data:image/jpeg;base64,{image})}}</style>"
    launcher_index.write_text(page.replace("</style>", "</style>\n" + background, 1), encoding="utf-8")


def find_iscc():
    found = shutil.which("ISCC.exe")
    if found:
        return Path(found)
    for folder in (os.getenv("LOCALAPPDATA", "") + "/Programs",
                   os.getenv("ProgramFiles(x86)", ""), os.getenv("ProgramFiles", "")):
        candidate = Path(folder) / "Inno Setup 6" / "ISCC.exe"
        if candidate.is_file():
            return candidate
    raise ValueError("Inno Setup 6 was not found. Pass --iscc with the path to ISCC.exe.")


def argument_parser():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("apk", type=Path, nargs="?")
    parser.add_argument("obb", type=Path, nargs="?")
    editions = parser.add_mutually_exclusive_group()
    editions.add_argument("--host-only", action="store_true",
                          help="build the Windows release installer that asks for local original game files")
    editions.add_argument("--offline", action="store_true",
                          help="build the Windows release installer with the verified APK and OBB")
    parser.add_argument("--bundle-webview2", action="store_true",
                        help="with --offline, embed the full runtime for air-gapped installation (larger than GitHub's asset limit)")
    parser.add_argument("--split", action="store_true",
                        help="create an offline setup executable with matching data volumes")
    parser.add_argument("--release-tag", default=R10_RELEASE_TAG)
    parser.add_argument("--upgrade-obb", type=Path, help="verified 460.9 input for the host-only import delta")
    parser.add_argument("--arch", choices=("x64", "arm64"), default="x64")
    parser.add_argument("--build", type=Path, default=Path(os.getenv("SHUTTLE_BUILD_DIR", ROOT / "build")))
    parser.add_argument("--core", type=Path,
                        help="optional compatibility check for an external copy of the core already in the APK")
    parser.add_argument("--aot-manifest", type=Path,
                        help="verified r10 AOT manifest to embed in the package")
    parser.add_argument("--aot-host", type=Path,
                        help="Windows x64 host from the same cross-runner artifact as the signed AOT bundle")
    parser.add_argument("--clang64", type=Path, help="MSYS2 clang64 directory (defaults to BUILD/msys/clang64)")
    parser.add_argument("--consent-dll", type=Path, help="consent DLL built for the selected architecture")
    parser.add_argument("--iscc", type=Path, help="path to ISCC.exe")
    parser.add_argument("--isolated-test", action="store_true",
                        help="build a test-only installer without shortcuts or uninstall registration")
    return parser


def parse_args(argv=None):
    parser = argument_parser()
    args = parser.parse_args(argv)
    if not re.fullmatch(r"original-native-26\.11\.1(?:-r[0-9]{1,5}(?:\.[0-9]+)?)?", args.release_tag):
        parser.error("--release-tag must match the packaged game version")
    if args.bundle_webview2 and not args.offline:
        parser.error("--bundle-webview2 requires --offline")
    if args.split and not args.bundle_webview2:
        parser.error("--split requires --offline --bundle-webview2")
    if args.aot_manifest and not args.aot_host:
        parser.error("r10 Windows x64 AOT installers require --aot-host from the same build artifact")
    if args.aot_host and not args.aot_manifest:
        parser.error("--aot-host requires its matching signed --aot-manifest")
    if args.upgrade_obb and not args.host_only:
        parser.error("--upgrade-obb requires --host-only")
    if args.host_only:
        if args.apk or args.obb or args.core:
            parser.error("--host-only does not accept original game files")
    elif not (args.apk and args.obb):
        parser.error("supply the APK and OBB or use --host-only")
    return args


def installer_defines(args):
    edition = "Windows" if args.host_only else "dev"
    output_name = f"PvZ2SHUTTLE-OriginalNative-Setup-26.11.1-{edition}-{args.arch}"
    if args.offline:
        variant = "Offline-Complete" if args.bundle_webview2 else "Offline"
        output_name = f"PvZ2SHUTTLE-OriginalNative-{variant}-Setup-26.11.1-Windows-{args.arch}"
    defines = {
        "Offline": "1" if args.offline else "0",
        "WebView2Bootstrap": "1" if args.offline and not args.bundle_webview2 else "0",
        "HostOnly": "1" if args.host_only else "0",
        "TargetArch": args.arch,
        "OutputName": output_name,
        "DiskParts": "1" if args.split else "0",
        "ObbName": OBB[0],
        "Obb4601": LEGACY_OBBS["460.1"],
        "Obb4602": LEGACY_OBBS["460.2"],
    }
    for name, (_, size, digest) in (("Apk", APK), ("Obb", OBB)):
        defines[f"{name}Size"] = str(size)
        defines[f"{name}Digest"] = digest
    if args.isolated_test:
        defines["IsolatedTest"] = "1"
        defines["OutputName"] = "TEST-" + output_name
    return defines


def write_recovery_list(stage):
    """Compile the permitted repair targets into setup, never read paths from disk."""
    names = {path.relative_to(stage).as_posix() for path in stage.rglob("*") if path.is_file()}
    names.update(("shuttle.ico", "shuttle.apk", (OBB_DIRECTORY / OBB[0]).as_posix()))
    lines = []
    for name in sorted(names):
        relative = name.replace("/", "\\").replace("'", "''")
        lines.append(f"  RecoverFile('{relative}');")
    (stage.parent / "recover-files.iss").write_text("\n".join(lines) + "\n", encoding="utf-8-sig")


def check_launcher_build(dll, sources=CONSENT_BUILD):
    """Keep a previous local build from silently shipping an older updater."""
    if not dll.is_file():
        raise ValueError(f"Missing launcher DLL: {dll}. Run consent-ui/build.ps1 for this architecture.")
    inputs = [sources / name for name in (
        "shuttle-launcher.cpp", "shuttle-consent.cpp", "shuttle-consent.h",
        "desktop-input.js.h", "build.ps1")]
    inputs.extend([INSTALLER / "diagnostics.h", INSTALLER / "update-path.h",
                   ROOT / "diagnostic-summary.h"])
    built = dll.stat().st_mtime_ns
    if any(source.stat().st_mtime_ns > built for source in inputs):
        raise ValueError("Launcher DLL is older than its inputs. Rebuild with consent-ui/build.ps1.")


def main():
    args = parse_args()
    args.build = args.build.resolve()
    consent_dir = args.build / "win-arm64/consent" if args.arch == "arm64" else CONSENT_BUILD / "dist"
    args.consent_dll = args.consent_dll or consent_dir / "shuttle-consent.dll"
    args.clang64 = (args.clang64 or args.build / "msys" / "clang64").resolve()
    output = args.build / "installer"
    if args.isolated_test:
        output = output / "isolated"
    if args.split:
        output = output / ("volumes-" + args.arch)
    try:
        if args.release_tag == R10_RELEASE_TAG and (args.offline or args.host_only):
            check_launcher_build(args.consent_dll)
        if args.core:
            check_file(args.core, *SHUTTLE_CORE[1:])
        iscc = args.iscc or find_iscc()
        if args.offline and not args.bundle_webview2:
            runtime, size, digest = WEBVIEW2_BOOTSTRAP
        else:
            runtime = f"MicrosoftEdgeWebView2RuntimeInstaller{args.arch.upper()}.exe"
            size, digest = WEBVIEW2_INPUT[args.arch]
        webview2 = args.build / "installer-deps" / runtime
        check_file(webview2, size, digest)
        defines = installer_defines(args)
        output_name = defines["OutputName"] + ".exe"
        output.mkdir(parents=True, exist_ok=True)
        with tempfile.TemporaryDirectory(dir=output, prefix="stage-") as temp:
            work = Path(temp)
            stage = work / "payload"
            stage.mkdir()
            stage_payload(args, stage)
            write_recovery_list(stage)
            defines.update(StageDir=stage, WebView2Setup=webview2)
            subprocess.run([iscc, "/Qp", *(f"/D{key}={value}" for key, value in defines.items()),
                            f"/O{work}", INSTALLER / "setup.iss"],
                           check=True)
            package = work / output_name
            if args.offline and not args.bundle_webview2 and package.stat().st_size >= GITHUB_ASSET_LIMIT:
                raise ValueError(f"{output_name} exceeds the GitHub release asset size limit")
            if args.split:
                parts = sorted(work.glob(defines["OutputName"] + "-*.bin"))
                if len(parts) < 2 or any(not 0 < p.stat().st_size < GITHUB_ASSET_LIMIT for p in [package, *parts]):
                    raise ValueError("Invalid offline installer volumes")
                checks = []
                for file in [package, *parts]:
                    with file.open("rb") as data:
                        checks.append(hashlib.file_digest(data, "sha256").hexdigest() + "  " + file.name)
                for part in parts:
                    part.replace(output / part.name)
                (output / "SHA256SUMS.txt").write_text("\n".join(checks) + "\n", encoding="ascii")
            package.replace(output / output_name)
    except (OSError, ValueError, KeyError, R10Error, subprocess.CalledProcessError) as exc:
        argument_parser().exit(1, f"Installer build failed: {exc}\n")
    print(output / output_name)


if __name__ == "__main__":
    main()
