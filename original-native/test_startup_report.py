"""Run the real shared failure formatter; never replace it with a test implementation."""
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parent
BUILD = Path(os.environ.get("SHUTTLE_BUILD_DIR", ROOT / "build"))

class StartupReportTests(unittest.TestCase):
    def test_preserves_translator_failure_and_bounds_message(self):
        driver = next(BUILD.glob("Reflourished-Darwin-*/runtime/src/translation-layer-next/husk-tl-pvz2.c"), None)
        clang = shutil.which("clang") or BUILD / "msys/clang64/bin/clang.exe"
        if not driver or not Path(clang).is_file():
            self.skipTest("Requires the patched runtime and Clang")
        source = driver.read_text(encoding="utf-8")
        self.assertIn("static char shuttle_start_error[640];", source)
        helper = source[source.index("static char shuttle_start_error[640];"):source.index("bool tl_pvz2_start(const tl_ga_config *cfg)")]
        harness = r"""
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#define tl_log_line(...) ((void)0)
""" + helper + r"""
int main(void) {
    if (shuttle_start_failed("code translation / linking", "unresolved symbol: fixture")) return 1;
    if (strcmp(shuttle_startup_error(), "code translation / linking: unresolved symbol: fixture")) return 2;
    char huge[2000]; memset(huge, 'x', sizeof huge); huge[1999] = 0;
    shuttle_start_failed("test", huge);
    return strlen(shuttle_startup_error()) != 639;
}
"""
        with tempfile.TemporaryDirectory() as tmp:
            exe = Path(tmp) / "failure-test.exe"
            subprocess.run([clang, "-x", "c", "-", "-o", exe], input=harness, text=True, check=True)
            subprocess.run([exe], check=True)

if __name__ == "__main__":
    unittest.main()
