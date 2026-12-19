"""Install the pinned yyjson sources used by the CDN reader on each platform."""
from hashlib import sha256
from pathlib import Path
import shutil
import subprocess
import sys
import tarfile


def prepare(driver):
    build = driver.parents[3]
    package = build / "yyjson.tgz"
    expected = "34e0f62a2bc11ab20d601e8ca1cc2b2079503aa45119a19133d89d19b94a0fae"
    if not package.is_file() or sha256(package.read_bytes()).hexdigest() != expected:
        subprocess.run(["curl", "-fsSL", "--retry", "3",
                        "https://codeload.github.com/ibireme/yyjson/tar.gz/refs/tags/0.13.0",
                        "-o", package], check=True)
    if sha256(package.read_bytes()).hexdigest() != expected:
        raise ValueError("Unexpected yyjson archive")
    with tarfile.open(package) as src:
        for name in ("src/yyjson.c", "src/yyjson.h", "LICENSE"):
            target = driver / Path(name).name if name != "LICENSE" else build / "yyjson-0.13.0/LICENSE"
            target.parent.mkdir(exist_ok=True)
            with src.extractfile("yyjson-0.13.0/" + name) as member:
                target.write_bytes(member.read())
    for header, consumers in {
        "shuttle-session.h": [driver / "husk-tl-egl.c", driver.parents[1] / "win/tl-win-compat.c"],
        "shuttle-content.h": [driver.parents[1] / "win/husk-tl-cdn-win.c"],
    }.items():
        source = Path(__file__).with_name(header)
        target = driver / header
        if not target.is_file() or source.read_bytes() != target.read_bytes():
            shutil.copyfile(source, target)
            # Upstream's incremental Windows build watches .c timestamps only.
            for consumer in consumers:
                if consumer.exists():
                    consumer.touch()


if __name__ == "__main__":
    prepare(Path(sys.argv[1]).resolve())
