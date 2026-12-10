"""Assemble and verify the Apple Silicon application archive."""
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

from inputs import APK, OBB, SHUTTLE_CORE, check_file, verify
from macos.build_host import REVISION


ROOT = Path(__file__).resolve().parents[1]
GAME_FILES = (
    ("SHUTTLE 26.10.1 APK", "shuttle.apk", *APK[1:]),
    ("main.460 expansion file (OBB)", *OBB),
    ("460.11 core (shuttle-core-460.11.so or libczProject_official.so)", *SHUTTLE_CORE),
)
GAME_INPUT_MANIFEST = [
    dict(Description=description, Name=name, Size=size, SHA256=digest)
    for description, name, size, digest in GAME_FILES
]
ANGLE_LIBRARIES = ("libEGL.dylib", "libGLESv2.dylib")


def verify_arm64(binary, kind):
    with binary.open("rb") as stream:
        magic, cpu, _, filetype = struct.unpack("<IIII", stream.read(16))
    if (magic, cpu, filetype) != (0xfeedfacf, 0x0100000c, kind):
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
    signed_code = {
        "MacOS/ShuttleNative",
        *(f"Frameworks/{name}" for name in ANGLE_LIBRARIES),
    }
    with ZipFile(path) as archive:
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
        for binary in signed_code:
            entry = archive.getinfo(prefix + binary)
            if entry.create_system != 3 or stat.S_IMODE(entry.external_attr >> 16) != 0o755:
                raise ValueError(f"Missing executable permissions: {binary}")
        if public:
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
    parser.add_argument("--signer", required=True)
    args = parser.parse_args()
    if args.public and (args.apk or args.obb):
        parser.error("the public archive must be built without game file arguments")
    if not args.public and not (args.apk and args.obb):
        parser.error("provide both APK and OBB paths for a local development archive, or use --public")
    build = args.build.resolve()
    host = build / "macos-arm64/ShuttleNative"
    verify_arm64(host, 2)
    core = build / SHUTTLE_CORE[0]
    if not args.public:
        verify(args.apk, args.obb)
        check_file(core, *SHUTTLE_CORE[1:])
    graphics = build / "macos-toolchain/electron-v38.0.0-darwin-arm64.zip"
    check_file(graphics, 112526264, "602d669ce7e7e390fecaaf71f6c5feeceb406006d6821a7527b8e77c4153d53a")
    version = "26.10.1" if args.public else "26.10.1-dev"
    output = build / "installer" / f"PvZ2SHUTTLE-OriginalNative-{version}-macOS-arm64.zip"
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
        if not args.public:
            shutil.copyfile(args.apk, resources / "shuttle.apk")
            shutil.copyfile(args.obb, resources / OBB[0])
            shutil.copyfile(core, resources / core.name)
        (contents / "Info.plist").write_bytes(plistlib.dumps(dict(
            CFBundleExecutable="ShuttleNative", CFBundleIdentifier="org.pvz2shuttle.originalnative",
            CFBundleName="PvZ 2 SHUTTLE", CFBundleShortVersionString="26.10.1", CFBundleVersion="261001",
            CFBundlePackageType="APPL", LSMinimumSystemVersion="14.0", NSHighResolutionCapable=True,
            ShuttlePublicBuild=args.public)))
        (resources / "GameInputs.plist").write_bytes(plistlib.dumps(GAME_INPUT_MANIFEST))
        notices = resources / "licenses"
        notices.mkdir()
        with ZipFile(graphics) as source:
            for name in ANGLE_LIBRARIES:
                entry = "Electron.app/Contents/Frameworks/Electron Framework.framework/Versions/A/Libraries/" + name
                target = frameworks / name
                target.write_bytes(source.read(entry))
                verify_arm64(target, 6)
            for name in ("LICENSE", "LICENSES.chromium.html"):
                (notices / name).write_bytes(source.read(name))
        upstream = build / f"Reflourished-Darwin-{REVISION}"
        for source in (upstream / "LICENSE", upstream / "runtime/win/licenses/zstd.txt",
                       ROOT / "installer/texture2ddecoder-notices.txt"):
            dest = "Reflourished-Darwin-GPL.txt" if source.name == "LICENSE" else source.name
            shutil.copyfile(source, notices / dest)
        subprocess.run([args.signer, "sign", app], check=True)
        verify_code_pages(executable, contents)
        for binary in frameworks.glob("*.dylib"):
            verify_code_pages(binary)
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
