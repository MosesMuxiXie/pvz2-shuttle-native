"""Assemble and verify the Apple Silicon development application archive."""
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

from inputs import OBB, check_file, verify
from installer.build_installer import SHUTTLE_CORE, UPSTREAM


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


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("apk", type=Path)
    parser.add_argument("obb", type=Path)
    parser.add_argument("--build", type=Path, default=Path(__file__).resolve().parents[1] / "build")
    parser.add_argument("--signer", required=True)
    args = parser.parse_args()
    build = args.build.resolve()
    host = build / "macos-arm64/ShuttleNative"
    verify_arm64(host, 2)
    verify(args.apk, args.obb)
    core = build / SHUTTLE_CORE[0]
    check_file(core, *SHUTTLE_CORE[1:])
    graphics = build / "macos-toolchain/electron-v38.0.0-darwin-arm64.zip"
    check_file(graphics, 112526264, "602d669ce7e7e390fecaaf71f6c5feeceb406006d6821a7527b8e77c4153d53a")
    output = build / "installer/PvZ2SHUTTLE-OriginalNative-26.10.1-dev-macOS-arm64.zip"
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
        shutil.copyfile(args.apk, resources / "shuttle.apk")
        shutil.copyfile(args.obb, resources / OBB[0])
        shutil.copyfile(core, resources / core.name)
        (contents / "Info.plist").write_bytes(plistlib.dumps(dict(
            CFBundleExecutable="ShuttleNative", CFBundleIdentifier="org.pvz2shuttle.originalnative",
            CFBundleName="PvZ 2 SHUTTLE", CFBundleShortVersionString="26.10.1", CFBundleVersion="261001",
            CFBundlePackageType="APPL", LSMinimumSystemVersion="14.0", NSHighResolutionCapable=True)))
        notices = resources / "licenses"
        notices.mkdir()
        with ZipFile(graphics) as source:
            for name in ("libEGL.dylib", "libGLESv2.dylib"):
                entry = "Electron.app/Contents/Frameworks/Electron Framework.framework/Versions/A/Libraries/" + name
                target = frameworks / name
                target.write_bytes(source.read(entry))
                verify_arm64(target, 6)
            for name in ("LICENSE", "LICENSES.chromium.html"):
                (notices / name).write_bytes(source.read(name))
        for source in (build / UPSTREAM / "LICENSE", build / UPSTREAM / "runtime/win/licenses/zstd.txt",
                       Path(__file__).resolve().parents[1] / "installer/texture2ddecoder-notices.txt"):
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
        with ZipFile(zip_path) as archive:
            if archive.testzip() is not None:
                raise ValueError("Damaged application archive")
            for path, digest in ((resources / OBB[0], OBB[2]), (resources / core.name, SHUTTLE_CORE[2])):
                with archive.open(path.relative_to(work).as_posix()) as src:
                    if hashlib.file_digest(src, "sha256").hexdigest() != digest:
                        raise ValueError(f"Damaged game input {path.name}")
        os.replace(zip_path, output)
    print(output)


if __name__ == "__main__":
    main()
