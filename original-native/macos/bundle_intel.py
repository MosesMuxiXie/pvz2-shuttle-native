"""Relocate the Intel host's Homebrew libraries into its application bundle."""
from pathlib import Path
import re
import shutil
import subprocess


def output(*args):
    return subprocess.check_output(args, text=True).strip()


def relocate(contents, host):
    frameworks = contents / "Frameworks"
    executable = contents / "MacOS/ShuttleNative"
    cellar = Path(output("brew", "--cellar")).resolve()
    llvm = Path(output("brew", "--prefix", "llvm")) / "lib"
    sources = {path.name: path for path in frameworks.glob("*.dylib")}
    pending = [(host, executable), *((path, path) for path in sources.values())]
    minimum = (14, 0)
    kegs = set()
    while pending:
        source, binary = pending.pop()
        command = ["install_name_tool"]
        lines = output("otool", "-L", binary).splitlines()[1:]
        if binary != executable:
            command.extend(["-id", "@rpath/" + binary.name])
            lines = lines[1:]  # LC_ID_DYLIB precedes the load commands.
        for line in lines:
            dep = line.strip().split(" (compatibility version", 1)[0]
            if dep.startswith(("/System/Library/", "/usr/lib/")):
                continue
            name = Path(dep).name
            if dep.startswith("@"):
                candidates = [source.parent / name, frameworks / name, llvm / name]
                origin = next((p for p in candidates if p.is_file()), None)
            else:
                origin = Path(dep)
            if origin is None or not origin.is_file():
                raise ValueError(f"Missing {dep} needed by {source}")
            origin = origin.resolve()
            if name not in sources:
                relative = origin.relative_to(cellar)
                keg = cellar.joinpath(*relative.parts[:2])
                kegs.add(keg)
                target = frameworks / name
                shutil.copyfile(origin, target)
                sources[name] = origin
                pending.append((origin, target))
            elif origin != sources[name].resolve() and origin != (frameworks / name).resolve():
                raise ValueError(f"Conflicting copies of {name}: {origin} and {sources[name]}")
            new = ("@executable_path/../Frameworks/" if binary == executable else "@loader_path/") + name
            if dep != new:
                command.extend(["-change", dep, new])
        # All bundled dependencies now resolve through explicit load paths.
        load_commands = output("otool", "-l", binary)
        for rpath in re.findall(r"^\s*cmd LC_RPATH\n\s*cmdsize \d+\n\s*path (.+?) \(offset \d+\)",
                                load_commands, re.M):
            if rpath.startswith("/"):
                command.extend(["-delete_rpath", rpath])
        if len(command) > 1:
            binary.chmod(0o755)
            subprocess.run([*command, binary], check=True)
        if output("lipo", "-archs", binary) != "x86_64":
            raise ValueError(f"Unexpected architectures in {binary}")
        versions = re.findall(r"^\s*minos\s+(\d+(?:\.\d+)*)", output("vtool", "-show-build", binary), re.M)
        for version in versions:
            minimum = max(minimum, tuple(map(int, version.split("."))))
    notices = contents / "Resources/licenses"
    for keg in sorted(kegs):
        dest = notices / keg.parent.name
        dest.mkdir(exist_ok=True)
        files = [p for p in keg.iterdir() if p.is_file() and
                 p.name.upper().startswith(("LICENSE", "LICENCE", "COPYING", "NOTICE", "COPYRIGHT"))]
        if not files:
            raise ValueError(f"No license found in {keg}")
        for path in files:
            shutil.copyfile(path, dest / path.name)
    return ".".join(map(str, minimum))
