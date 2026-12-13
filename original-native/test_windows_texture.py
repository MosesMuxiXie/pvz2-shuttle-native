"""The C EGL bridge releases the C++ decoder's result with tl_free on Windows."""
from pathlib import Path
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parent


class WindowsTextureTests(unittest.TestCase):
    def test_astc_uses_the_windows_bridge_allocator(self):
        clang = ROOT / "build/msys/clang64/bin/clang++.exe"
        decoder = ROOT / "build/texture2ddecoder-1.0.6/src/Texture2DDecoder"
        if not clang.is_file() or not (decoder / "astc.h").is_file():
            self.skipTest("Requires Windows build inputs")
        harness = r"""
#include "shuttle-astc.cpp"
static uint32_t storage[16];
extern "C" void *tl_malloc(size_t size) {
    return size == sizeof storage ? storage : nullptr;
}
int decode_astc(const uint8_t *, long, long, int, int, uint32_t *) { return 1; }
int main() {
    uint8_t data[16] = {};
    auto *p = shuttle_decode_astc(0x93b0, 4, 4, sizeof data, data);
    return p != reinterpret_cast<unsigned char *>(storage);
}
"""
        with tempfile.TemporaryDirectory() as temp:
            exe = Path(temp) / "test-astc.exe"
            subprocess.run([clang, "-I", decoder, "-I", ROOT, "-static", "-x", "c++", "-", "-o", exe],
                           input=harness, text=True, check=True)
            subprocess.run([exe], check=True)
