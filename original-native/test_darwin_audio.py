"""Check guest audio library selection in the patched Darwin loader."""
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parent
BUILD = Path(os.environ.get("SHUTTLE_BUILD_DIR", ROOT / "build")).resolve()


class DarwinAudioTests(unittest.TestCase):
    def test_only_offer_backends_with_callable_guest_callbacks(self):
        clang = shutil.which("clang") or BUILD / "msys/clang64/bin/clang.exe"
        driver = next(BUILD.glob("Reflourished-Darwin-*/runtime/src/translation-layer-next/husk-tl-bionic.c"), None)
        if not driver or not Path(clang).exists():
            self.skipTest("Requires the patched runtime and Clang")
        code = driver.read_text(encoding="utf-8")
        start = code.index("bool tl_bionic_is_system_lib(const char *soname)\n{")
        loader = code[start:code.index("\n}", start) + 2]
        prefix = """
#include <stdbool.h>
#include <string.h>
#ifndef __APPLE__
#define __APPLE__ 1
#endif
#undef __x86_64__
#undef __aarch64__
"""
        for arch, expected in [("x86_64", "false"), ("aarch64", "true")]:
            with self.subTest(arch=arch), tempfile.TemporaryDirectory() as folder:
                probe = prefix + f"#define __{arch}__ 1\n" + loader + """
int main(void) {
    if (!tl_bionic_is_system_lib("libOpenSLES.so")) return 1;
    if (tl_bionic_is_system_lib("libaaudio.so") != EXPECTED) return 2;
    if (!tl_bionic_is_system_lib("libEGL.so")) return 3;
    return 0;
}
"""
                binary = Path(folder) / "audio-probe.exe"
                subprocess.run([clang, "-x", "c", f"-DEXPECTED={expected}", "-", "-o", binary],
                               input=probe, text=True, check=True)
                result = subprocess.run([binary])
                self.assertEqual(result.returncode, 0, f"{arch} selected an unsupported audio backend")
