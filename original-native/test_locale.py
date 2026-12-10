"""Build and run the production locale JNI callbacks against Windows NLS."""

from pathlib import Path
import os
import shutil
import subprocess
import tarfile
import tempfile


HERE = Path(__file__).resolve().parent
BUILD = HERE / "build"
RUNTIME = next(BUILD.glob("Reflourished-Darwin-*/runtime"))
ARCHIVE = BUILD / "upstream.tgz"
PROBE = BUILD / "locale-probe"
TOOLS = BUILD / "msys" / "clang64" / "bin"
SOURCE_OVERLAY = HERE / "shuttle-runtime.patch"
PATCH = shutil.which("patch")
if PATCH is None:
    git_patch = Path(os.environ.get("ProgramFiles", "C:/Program Files")) / "Git" / "usr" / "bin" / "patch.exe"
    PATCH = str(git_patch) if git_patch.is_file() else None


def overlay_paths() -> set[str]:
    paths = set()
    for line in SOURCE_OVERLAY.read_text(encoding="utf-8").splitlines():
        if line.startswith("--- a/"):
            paths.add(line[6:])
    return paths


def prepare_source_copy(destination: Path) -> Path:
    if PATCH is None:
        raise RuntimeError("patch is required to apply the runtime overlay in the test copy")

    runtime_root = RUNTIME.parent.name
    with tarfile.open(ARCHIVE) as archive:
        for relative_path in overlay_paths():
            member_name = f"{runtime_root}/{relative_path}"
            member = archive.extractfile(member_name)
            if member is None:
                raise FileNotFoundError(f"Missing upstream source file {member_name}")
            output = destination / relative_path
            output.parent.mkdir(parents=True, exist_ok=True)
            output.write_bytes(member.read())

    subprocess.run(
        [PATCH, "--batch", "--forward", "-p1"],
        input=SOURCE_OVERLAY.read_bytes(),
        cwd=destination,
        check=True,
    )

    next_layer = destination / "runtime" / "src" / "translation-layer-next"
    patched_driver = next_layer / "husk-tl-pvz2.c"
    if '#include "shuttle-locale.inc"' not in patched_driver.read_text(encoding="utf-8"):
        raise RuntimeError("The runtime overlay does not include the shared locale callbacks")
    shutil.copyfile(HERE / "shuttle-locale.inc", next_layer / "shuttle-locale.inc")
    return next_layer


def build_and_run(include_dir: Path, output: Path) -> None:
    harness = include_dir / "locale_method_test.c"
    shutil.copyfile(HERE / "tests" / "locale_method_test.c", harness)

    environment = dict(os.environ)
    environment["PATH"] = str(TOOLS) + os.pathsep + environment["PATH"]
    flags = [
        "-std=gnu11",
        "-O1",
        "-D_WIN32_WINNT=0x0A00",
        "-DWINVER=0x0A00",
    ]

    test_object = output.with_suffix(".o")
    subprocess.run(
        [str(TOOLS / "clang.exe"), *flags, "-c", str(harness), "-o", str(test_object)],
        check=True,
        env=environment,
    )

    subprocess.run(
        [str(TOOLS / "clang++.exe"), "-o", str(output), str(test_object), "-lkernel32"],
        check=True,
        env=environment,
    )
    subprocess.run([str(output)], check=True, env=environment)


def main() -> None:
    with tempfile.TemporaryDirectory(prefix="locale-test-", dir=PROBE) as temporary:
        destination = Path(temporary)
        include_dir = prepare_source_copy(destination)
        build_and_run(include_dir, destination / "locale-method-test.exe")


if __name__ == "__main__":
    main()
