"""Run the diagnostic on verified inputs using a private cache and log."""
import argparse
import os
from pathlib import Path
import shutil
import subprocess
import tempfile

from inputs import APK, check_file, verify

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("apk", type=Path)
parser.add_argument("obb", type=Path)
parser.add_argument("--build", type=Path, default=Path(__file__).resolve().parent / "build")
args = parser.parse_args()
verify(args.apk, args.obb)
build = args.build.resolve()
exe = build / "bin" / "shuttle-probe.exe"
if not exe.is_file():
    parser.exit(1, f"Build the probe first: {exe}\n")
for directory in ("probe-data", "probe-cache"):
    (build / directory).mkdir(exist_ok=True)
# The upstream ANSI ZIP reader must receive a relative ASCII path.
apk = build / "shuttle.apk"
try:
    check_file(apk, *APK[1:])
except (FileNotFoundError, ValueError):
    with tempfile.NamedTemporaryFile(dir=build, delete=False) as dest:
        tmp = Path(dest.name)
    try:
        shutil.copyfile(args.apk, tmp)
        check_file(tmp, *APK[1:])
        os.replace(tmp, apk)
    finally:
        tmp.unlink(missing_ok=True)
env = os.environ.copy()
local_tools = build / "msys" / "clang64" / "bin"
if local_tools.is_dir():
    env["PATH"] = str(local_tools) + os.pathsep + env["PATH"]
env.setdefault("TL_X64_JOBS", "6")
log = build / "probe.log"
print(f"Running the native diagnostic. Log: {log}", flush=True)
with log.open("wb") as output:
    result = subprocess.run([exe, "shuttle.apk", "probe-data", "probe-cache"],
                            cwd=build, env=env, stdout=output, stderr=subprocess.STDOUT)
raise SystemExit(result.returncode)
