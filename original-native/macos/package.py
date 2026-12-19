"""Assemble and verify the SHUTTLE macOS application archive."""
import argparse
import hashlib
import os
from pathlib import Path
import plistlib
import shutil
import stat
import struct
import subprocess
import tempfile
from zipfile import ZIP_DEFLATED, ZIP_STORED, ZipFile, ZipInfo

from launcher_page import launcher_page
from inputs import APK, OBB, LEGACY_OBBS, check_file, verify, write_obb_delta
from r10_runtime import RELEASE_TAG, R10Error
from aot_contract import stage_bundle
from macos.build_host import REVISION
from macos.bundle_intel import relocate


ROOT = Path(__file__).resolve().parents[1]
GAME_FILES = (
    ("SHUTTLE 26.11.1 APK", "shuttle.apk", *APK[1:]),
    ("SHUTTLE main.460 expansion file (OBB)", *OBB),
)
GAME_INPUT_MANIFEST = [
    dict(Description=description, Name=name, Size=size, SHA256=digest)
    for description, name, size, digest in GAME_FILES
]
GAME_INPUT_MANIFEST[1]["LegacySHA256"] = {digest: v for v, digest in LEGACY_OBBS.items()}
ANGLE_LIBRARIES = ("libEGL.dylib", "libGLESv2.dylib")


GRAPHICS = {
    "arm64": ("arm64", 112526264, "602d669ce7e7e390fecaaf71f6c5feeceb406006d6821a7527b8e77c4153d53a"),
    "x86_64": ("x64", 117810498, "5e5b03a075285c0000dc0a8b874348594b30603ead61b5581f675303b27879e6"),
}


def verify_macho(binary, kind, arch):
    with binary.open("rb") as stream:
        magic, cpu, _, filetype = struct.unpack("<IIII", stream.read(16))
    expected = {"arm64": 0x0100000c, "x86_64": 0x01000007}[arch]
    if (magic, cpu, filetype) != (0xfeedfacf, expected, kind):
        raise ValueError(f"Unexpected Mach-O type or architecture in {binary}")


def verify_code_pages(binary, contents=None):
    """Check the ad-hoc CodeDirectory against each page and the bundle's special slots."""
    image = binary.read_bytes()
    commands = struct.unpack_from("<I", image, 16)[0]
    pos = 32
    for _ in range(commands):
        cmd, size = struct.unpack_from("<II", image, pos)
        if cmd == 0x1d:  # LC_CODE_SIGNATURE
            offset, length = struct.unpack_from("<II", image, pos + 8)
            break
        pos += size
    else:
        raise ValueError(f"Missing code signature in {binary}")
    blob = image[offset:offset + length]
    magic, size, count = struct.unpack_from(">III", blob)
    if magic != 0xfade0cc0 or size > len(blob):
        raise ValueError("Invalid embedded signature")
    for i in range(count):
        slot, start = struct.unpack_from(">II", blob, 12 + 8*i)
        if slot == 0:
            break
    else:
        raise ValueError("Missing CodeDirectory")
    cd = blob[start:]
    magic, _, _, flags, hashes, _, specials, pages, limit = struct.unpack_from(">9I", cd)
    hash_size, hash_type, _, power = struct.unpack_from("4B", cd, 36)
    if magic != 0xfade0c02 or not flags & 2 or (hash_type, hash_size) != (2, 32) or limit != offset:
        raise ValueError(f"Unexpected CodeDirectory in {binary}")
    page = 1 << power
    if pages != (limit + page - 1) // page:
        raise ValueError("Incorrect number of signed pages")
    for i in range(pages):
        expected = cd[hashes+i*32:hashes+(i+1)*32]
        if hashlib.sha256(image[i*page:min((i+1)*page, limit)]).digest() != expected:
            raise ValueError(f"Invalid code page {i} in {binary}")
    if contents:
        for slot, name in ((1, "Info.plist"), (3, "_CodeSignature/CodeResources")):
            expected = cd[hashes-32*slot:hashes-32*(slot-1)]
            if slot > specials or hashlib.sha256((contents / name).read_bytes()).digest() != expected:
                raise ValueError(f"Invalid signature slot for {name}")


def verify_archive(path, *, public):
    prefix = "PvZ 2 SHUTTLE.app/Contents/"
    with ZipFile(path) as archive:
        signed_code = {prefix + "MacOS/ShuttleNative",
                       *(prefix + "Frameworks/" + name for name in ANGLE_LIBRARIES)}
        signed_code.update(name for name in archive.namelist()
                           if name.startswith(prefix + "Frameworks/") and name.endswith(".dylib"))
        if archive.testzip() is not None:
            raise ValueError("Damaged application archive")
        bundle = plistlib.loads(archive.read(prefix + "Info.plist"))
        manifest_path = "Resources/GameInputs.plist"
        manifest_bytes = archive.read(prefix + manifest_path)
        if bundle.get("ShuttlePublicBuild") != public or plistlib.loads(manifest_bytes) != GAME_INPUT_MANIFEST:
            raise ValueError("Incorrect game input mode or manifest")
        resources = plistlib.loads(archive.read(prefix + "_CodeSignature/CodeResources"))
        if resources.get("files2", {}).get(manifest_path, {}).get("hash2") != hashlib.sha256(manifest_bytes).digest():
            raise ValueError("The game input manifest is missing its signed resource hash")
        launcher_path = "Resources/Launcher.html"
        launcher_bytes = archive.read(prefix + launcher_path)
        if resources.get("files2", {}).get(launcher_path, {}).get("hash2") != hashlib.sha256(launcher_bytes).digest():
            raise ValueError("The launcher page is missing its signed resource hash")
        for binary in signed_code:
            entry = archive.getinfo(binary)
            if entry.create_system != 3 or stat.S_IMODE(entry.external_attr >> 16) != 0o755:
                raise ValueError(f"Missing executable permissions: {binary}")
        if public:
            delta = "Resources/obb-460.9.delta"
            if resources["files2"][delta]["hash2"] != hashlib.sha256(archive.read(prefix + delta)).digest():
                raise ValueError("Invalid OBB upgrade resource")
            extensions = {".apk", ".obb", ".so", ".dat"}
            if any(Path(name).suffix.lower() in extensions for name in archive.namelist()):
                raise ValueError("The public application archive contains original game files")
        else:
            for _, name, size, digest in GAME_FILES:
                entry = archive.getinfo(prefix + "Resources/" + name)
                with archive.open(entry) as src:
                    if entry.file_size != size or hashlib.file_digest(src, "sha256").hexdigest() != digest:
                        raise ValueError(f"Damaged game input {name}")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("apk", type=Path, nargs="?")
    parser.add_argument("obb", type=Path, nargs="?")
    parser.add_argument("--public", action="store_true", help="build a ZIP that imports original files at first launch")
    parser.add_argument("--build", type=Path, default=ROOT / "build")
    parser.add_argument("--arch", choices=GRAPHICS, default="arm64")
    parser.add_argument("--signer", help="rcodesign executable (defaults to native codesign)")
    parser.add_argument("--translation-probe", action="store_true",
                        help="build the Intel CI development host used to generate AOT files")
    parser.add_argument("--aot", type=Path, help="verified t3 AOT directory containing manifest.json")
    args = parser.parse_args()
    if args.public and (args.apk or args.obb):
        parser.error("the public archive must be built without game file arguments")
    if not args.public and not (args.apk and args.obb):
        parser.error("provide both APK and OBB paths for a local development archive, or use --public")
    build = args.build.resolve()
    host = build / f"macos-{args.arch}/ShuttleNative"
    verify_macho(host, 2, args.arch)
    if not args.public:
        verify(args.apk, args.obb)
    if args.translation_probe and (not args.public or args.aot or args.arch != "x86_64"):
        raise R10Error("translation probes require the standalone Intel test host")
    if args.aot and args.arch != "x86_64":
        raise R10Error("native ARM64 applications do not use x64 AOT components")
    if args.arch == "x86_64" and not args.aot and not args.translation_probe:
        raise R10Error("t3 Intel packages require --aot")
    suffix, size, digest = GRAPHICS[args.arch]
    graphics = build / f"macos-toolchain/electron-v38.0.0-darwin-{suffix}.zip"
    check_file(graphics, size, digest)
    version = "26.11.1" if args.public else "26.11.1-dev"
    output = build / "installer" / f"PvZ2SHUTTLE-OriginalNative-{version}-macOS-{args.arch}.zip"
    output.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=output.parent) as tmp:
        work = Path(tmp)
        app = work / "PvZ 2 SHUTTLE.app"
        contents = app / "Contents"
        resources = contents / "Resources"
        frameworks = contents / "Frameworks"
        executable = contents / "MacOS/ShuttleNative"
        for directory in (resources, frameworks, executable.parent):
            directory.mkdir(parents=True, exist_ok=True)
        shutil.copy2(host, executable)
        if args.public:
            write_obb_delta(build / "release-inputs" / OBB[0], resources / "obb-460.9.delta")
        else:
            shutil.copyfile(args.apk, resources / "shuttle.apk")
            shutil.copyfile(args.obb, resources / OBB[0])
        if args.aot:
            stage_bundle(args.aot / "manifest.json", resources / "aot", "macOS-x86_64")
        (contents / "Info.plist").write_bytes(plistlib.dumps(dict(
            CFBundleExecutable="ShuttleNative", CFBundleIdentifier="org.pvz2shuttle.originalnative",
            CFBundleName="PvZ 2 SHUTTLE", CFBundleShortVersionString="26.11.1", CFBundleVersion="261219",
            CFBundlePackageType="APPL", LSMinimumSystemVersion="14.0", NSHighResolutionCapable=True,
            ShuttlePublicBuild=args.public, ShuttleAOT=bool(args.aot), ShuttleReleaseTag=RELEASE_TAG)))
        (resources / "GameInputs.plist").write_bytes(plistlib.dumps(GAME_INPUT_MANIFEST))
        (resources / "Launcher.html").write_text(launcher_page(), encoding="utf-8")
        notices = resources / "licenses"
        notices.mkdir()
        shutil.copyfile(build / "yyjson-0.13.0/LICENSE", notices / "yyjson.txt")
        with ZipFile(graphics) as source:
            for name in ANGLE_LIBRARIES:
                entry = "Electron.app/Contents/Frameworks/Electron Framework.framework/Versions/A/Libraries/" + name
                target = frameworks / name
                target.write_bytes(source.read(entry))
                verify_macho(target, 6, args.arch)
            for name in ("LICENSE", "LICENSES.chromium.html"):
                (notices / name).write_bytes(source.read(name))
        upstream = build / f"Reflourished-Darwin-{REVISION}"
        for source in (upstream / "LICENSE", upstream / "runtime/win/licenses/zstd.txt",
                       ROOT / "installer/texture2ddecoder-notices.txt"):
            dest = "Reflourished-Darwin-GPL-2.0.txt" if source.name == "LICENSE" else source.name
            shutil.copyfile(source, notices / dest)
        if args.arch == "x86_64":
            crypto = Path(subprocess.check_output(["brew", "--prefix", "openssl@3"], text=True).strip())
            license_path = next(f for f in crypto.resolve().glob("LICENSE*") if f.is_file())
            shutil.copyfile(license_path, notices / "OpenSSL.txt")
            shutil.copyfile(ROOT / "licenses/ScarletNX-GPL-3.0.txt", notices / "ScarletNX-GPL-3.0.txt")
            plist = contents / "Info.plist"
            info = plistlib.loads(plist.read_bytes())
            info["LSMinimumSystemVersion"] = relocate(contents, host)
            plist.write_bytes(plistlib.dumps(info))
        if args.signer:
            subprocess.run([args.signer, "sign", app], check=True)
            verify_code_pages(executable, contents)
            for binary in frameworks.glob("*.dylib"):
                verify_code_pages(binary)
        else:
            for binary in sorted(frameworks.glob("*.dylib")):
                subprocess.run(["codesign", "--force", "--sign", "-", binary], check=True)
            subprocess.run(["codesign", "--force", "--sign", "-", app], check=True)
            subprocess.run(["codesign", "--verify", "--deep", "--strict", app], check=True)
        zip_path = work / output.name
        with ZipFile(zip_path, "w", allowZip64=True) as archive:
            for path in sorted(app.rglob("*")):
                if not path.is_file():
                    continue
                info = ZipInfo.from_file(path, str(path.relative_to(work)))
                info.create_system = 3
                mode = 0o755 if path == executable or path.suffix == ".dylib" else 0o644
                info.external_attr = (stat.S_IFREG | mode) << 16
                info.compress_type = ZIP_STORED if path.suffix in (".obb", ".apk") else ZIP_DEFLATED
                with path.open("rb") as src, archive.open(info, "w", force_zip64=True) as dst:
                    shutil.copyfileobj(src, dst, 1024 * 1024)
        verify_archive(zip_path, public=args.public)
        os.replace(zip_path, output)
    print(output)


if __name__ == "__main__":
    main()
