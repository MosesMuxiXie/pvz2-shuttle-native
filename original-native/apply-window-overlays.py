"""Apply the SHUTTLE overlays to the exact upstream sources in a build directory."""
import hashlib
from pathlib import Path
import shutil
import subprocess
import sys
import tarfile
import tempfile

here = Path(__file__).resolve().parent
root = Path(sys.argv[1]).resolve()
archive = root.parent / "upstream.tgz"
overlays = ["shuttle-bionic.patch", "shuttle-driver.patch",
            "shuttle-startup.patch", "shuttle-activity.patch", "shuttle-runtime.patch", "shuttle-services.patch", "shuttle-glu.patch", "shuttle-classloader.patch", "shuttle-loading.patch", "shuttle-thread-exit.patch", "shuttle-platform.patch", "shuttle-diagnostic.patch", "shuttle-textures.patch", "shuttle-audio.patch", "shuttle-ctype.patch", "shuttle-core.patch", "shuttle-cdn.patch", "shuttle-quality.patch", "shuttle-intel.patch", "shuttle-fps.patch", "shuttle-first-frame.patch", "shuttle-darwin.patch", "shuttle-startup-report.patch", "shuttle-cache-only.patch", "shuttle-crash-report.patch", "shuttle-core-init.patch", "shuttle-precompile-stubs.patch", "shuttle-log-output.patch", "shuttle-signed-aot.patch", "shuttle-init-status.patch", "shuttle-post-init.patch", "shuttle-indirect.patch", "shuttle-collect.patch", "shuttle-network.patch", "shuttle-session.patch"]
with archive.open("rb") as stream:
    digest = hashlib.file_digest(stream, "sha256").hexdigest()
if digest != "26a6a183585d81cc55f82bba1aabacf855ba4046f165074b7c84c26ee9a17800":
    sys.exit("Unexpected Reflourished-Darwin source archive.")
with tempfile.TemporaryDirectory(dir=root.parent) as temp:
    stage = Path(temp)
    # Builds from 26.10.1 may still contain the external-core loader.
    # Restore it from upstream even though current overlays no longer modify it.
    paths = {"runtime/src/translation-layer-next/husk-tl-ld.c"}
    for overlay in overlays:
        for line in (here / overlay).read_text(encoding="utf-8").splitlines():
            if line.startswith("--- a/"):
                paths.add(line[6:])
    with tarfile.open(archive) as tar:
        for name in paths:
            dest = stage / name
            dest.parent.mkdir(parents=True, exist_ok=True)
            with tar.extractfile(root.name + "/" + name) as src:
                dest.write_bytes(src.read())
    for overlay in overlays:
        with (here / overlay).open("rb") as patch:
            subprocess.run(["patch", "--batch", "--forward", "-p1"], stdin=patch,
                           cwd=stage, check=True)
    for name in paths:
        dest = root / name
        if dest.read_bytes() != (stage / name).read_bytes():
            shutil.copyfile(stage / name, dest)
