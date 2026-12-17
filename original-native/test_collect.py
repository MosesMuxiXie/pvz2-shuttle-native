"""Compile the real collect overlay against an isolated, deterministic drop pool."""
import hashlib
import os
from pathlib import Path
import shutil
import subprocess
import tarfile
import tempfile
import unittest


ROOT = Path(__file__).resolve().parent
BUILD = Path(os.environ.get("SHUTTLE_BUILD_DIR", ROOT / "build"))
ARCHIVE = BUILD / "upstream.tgz"
CC = shutil.which("clang") or BUILD / "msys/clang64/bin/clang.exe"
PATCH = shutil.which("patch") or Path(os.environ.get("ProgramFiles", "C:/Program Files")) / "Git/usr/bin/patch.exe"


class CollectTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        if not ARCHIVE.is_file() or not Path(CC).is_file() or not Path(PATCH).is_file():
            raise unittest.SkipTest("requires the pinned runtime source, clang and patch")
        if hashlib.sha256(ARCHIVE.read_bytes()).hexdigest() != (
                "26a6a183585d81cc55f82bba1aabacf855ba4046f165074b7c84c26ee9a17800"):
            raise ValueError("unexpected upstream runtime archive")
        temp = tempfile.TemporaryDirectory()
        cls.addClassCleanup(temp.cleanup)
        work = Path(temp.name)
        source = work / "runtime/src/translation-layer-next/husk-tl-pvz2.c"
        source.parent.mkdir(parents=True)
        with tarfile.open(ARCHIVE) as archive:
            member, = [m for m in archive if m.name.endswith("/" + source.relative_to(work).as_posix())]
            source.write_bytes(archive.extractfile(member).read())
        subprocess.run([PATCH, "--batch", "--forward", "-p1"], cwd=work, check=True,
                       input=(ROOT / "shuttle-collect.patch").read_bytes())
        code = source.read_text(encoding="utf-8")
        start = code.index("/* SHUTTLE 26.11.1 only.")
        end = code.index("\n}\n", code.index("static void guest_collect_sun(void)", start))
        (work / "collect.inc").write_text(code[start:end + 3], encoding="utf-8")
        cls.exe = work / "test-collect.exe"
        subprocess.run([CC, "-std=c11", "-Wall", "-Wextra", "-Werror", "-I", work,
                        ROOT / "tests/collect.c", "-o", cls.exe], check=True)

    def test_allowed_drops_disabled_objects_and_repeated_press(self):
        subprocess.run([self.exe, "drops"], check=True, timeout=10)

    def test_paused_modal_text_focus_and_wrong_build(self):
        subprocess.run([self.exe, "inactive"], check=True, timeout=10)

    def test_invalid_reference_and_iterator_cleanup(self):
        subprocess.run([self.exe, "failure"], check=True, timeout=10)
