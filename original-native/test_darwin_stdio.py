"""Exercise the Darwin FORTIFY bridge with the Android caller's argument order."""
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parent
BUILD = Path(os.environ.get("SHUTTLE_BUILD_DIR", ROOT / "build")).resolve()


class DarwinStdioTests(unittest.TestCase):
    def test_checked_read_passes_stream_before_capacity(self):
        clang = shutil.which("clang") or BUILD / "msys/clang64/bin/clang.exe"
        driver = next(BUILD.glob("Reflourished-Darwin-*/runtime/src/translation-layer-next/husk-tl-bionic-sys.c"), None)
        if not driver or not Path(clang).exists():
            self.skipTest("Requires the patched runtime and Clang")
        source = driver.read_text(encoding="utf-8")
        start = source.index("typedef size_t (*fread_fn)")
        end = source.index("\n}", source.index("static size_t b___fread_chk", start)) + 2
        harness = r"""
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define tl_log_line(...) fprintf(stderr, __VA_ARGS__)
#define abort() exit(99)
static void *tl_bionic_find(const char *name) {
    return strcmp(name, "fread") ? NULL : (void *)fread;
}
""" + source[start:end] + r"""
int main(void) {
    char buffer[16] = {0};
    FILE *stream = tmpfile();
    if (!stream) return 2;
    fputs("hello", stream);
    rewind(stream);
    typedef size_t (*checked_read)(void *, size_t, size_t, void *, size_t);
    checked_read read_guest = (checked_read)b___fread_chk;
    size_t count = read_guest(buffer, 1, 5, stream, sizeof buffer);
    fclose(stream);
    return count != 5 || strcmp(buffer, "hello");
}
"""
        with tempfile.TemporaryDirectory() as folder:
            binary = Path(folder) / "checked-read.exe"
            subprocess.run([clang, "-x", "c", "-", "-o", binary], input=harness, text=True, check=True)
            result = subprocess.run([binary], capture_output=True, text=True)
            self.assertEqual(result.returncode, 0, result.stderr)
