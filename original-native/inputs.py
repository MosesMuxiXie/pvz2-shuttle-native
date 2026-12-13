"""Verify the SHUTTLE build inputs before invoking the native host."""
import argparse
import hashlib
import struct
from pathlib import Path
from zipfile import ZipFile

APK = ("PvZ 2 SHUTTLE v26.11.1.apk", 48419089,
       "003f08210bbe737ffa5315dda2d5b8aed836aa59ebd52ada0dfa5c9dcedc716a")
OBB = ("main.460.com.ea.game.pvz2_shu.obb", 2096463872,
       "93d92e784e9d8e7ff6d006cec1245ca7305a47462efd0ab727b7bf1e3e1496be")
SHUTTLE_CORE = ("shuttle-core-460.11.so", 5317824,
                "0083d72b1fde41f284a5c42ef3a86ac2c5f1f6820d544df5f340729de05b0c19")
GAME = ("lib/arm64-v8a/libPVZ2.so", 42730120,
        "3529dd6cdd3a3b92187cc8584c42903106f20083a43f6d6311713f43a4cff944")
LEGACY_OBBS = {
    "460.1": "b0173af535fd0b596f2b928ff43f755482cc2b1498136d12c20f5405cf28f371",
    "460.2": "9fe5fa4a03b4657e49ffe6f58f7b72c19d9f08c1c2259728b13e02fd16945795",
}


def write_obb_delta(obb, destination):
    """Extract only the 460.9 ranges not shared with BOTH verified base files.

    Each record specifies a literal range, then the offset and length to
    copy from the selected OBB. Offsets are in bytes, with 4 KiB alignment.
    """
    check_file(obb, *OBB[1:])
    # Output offset after literal, end of shared range, displacement in base.
    runs = (
        (4771840, 239095808, 4096),
        (239976448, 387637248, 884736),
        (387751936, 387936256, 884736),
        (389980160, 1997922304, 884736),
        (1997930496, 1998016512, 884736),
        (2004484096, 2096463872, 884736),
    )
    with obb.open("rb") as source, destination.open("xb") as out:
        offset = 0
        for start, end, displacement in runs:
            source.seek(offset)
            data = source.read(start - offset)
            if len(data) != start - offset:
                raise ValueError("Incomplete 460.9 upgrade data")
            out.write(struct.pack("<III", len(data), start - displacement, end - start))
            out.write(data)
            offset = end


def check_stream(file, name, size, expected_size, expected_digest):
    if size != expected_size:
        raise ValueError(f"{name}: size {size}, expected {expected_size}")
    digest = hashlib.file_digest(file, "sha256").hexdigest()
    if digest != expected_digest:
        raise ValueError(f"{name}: SHA-256 {digest}, expected {expected_digest}")


def check_file(path, size, digest):
    with path.open("rb") as file:
        check_stream(file, path, path.stat().st_size, size, digest)


def verify(apk, obb):
    check_file(apk, *APK[1:])
    check_file(obb, *OBB[1:])
    with ZipFile(apk) as archive:
        for name, size, digest in (GAME, ("lib/arm64-v8a/libczProject.so", *SHUTTLE_CORE[1:])):
            info = archive.getinfo(name)
            with archive.open(info) as file:
                check_stream(file, name, info.file_size, size, digest)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("apk", type=Path)
    parser.add_argument("obb", type=Path)
    args = parser.parse_args()
    try:
        verify(args.apk, args.obb)
    except (ValueError, OSError, KeyError) as exc:
        parser.exit(1, f"{exc}\n")
    print("Verified SHUTTLE 26.11.1 APK, OBB and ARM64 game library.")
