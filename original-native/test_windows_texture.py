"""The C EGL bridge releases the C++ decoder's result with tl_free on Windows."""
from pathlib import Path
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parent


class WindowsTextureTests(unittest.TestCase):
    def test_strips_match_whole_astc_for_all_block_sizes(self):
        clang = ROOT / "build/msys/clang64/bin/clang++.exe"
        decoder = ROOT / "build/texture2ddecoder-1.0.6/src/Texture2DDecoder"
        if not clang.is_file() or not (decoder / "astc.cpp").is_file():
            self.skipTest("Requires Windows build inputs")
        harness = r"""
#include "shuttle-astc.cpp"
#include <cassert>
#include <cstring>
#include <vector>
extern "C" void *tl_malloc(size_t size) { return std::malloc(size); }
static std::vector<unsigned char> output;
static int next_y, calls, internal;
static void start(unsigned, int, int fmt, int w, int h, int, unsigned, unsigned, const void *data) {
    assert(!data);
    output.assign(w*h*4, 0);
    internal = fmt;
    next_y = calls = 0;
}
static void upload(unsigned, int, int x, int y, int w, int h, unsigned, unsigned, const void *data) {
    assert(!x && y == next_y && (y+h)*w*4 <= output.size());
    memcpy(output.data()+y*w*4, data, w*h*4);
    next_y += h;
    ++calls;
}
int main() {
    const int w=137, h=119;
    for (unsigned i=0; i<14; ++i) for (unsigned base : {0x93b0, 0x93d0}) {
        const int bw=footprint[i][0], bh=footprint[i][1], n=((w+bw-1)/bw)*((h+bh-1)/bh);
        std::vector<unsigned char> blocks(16*n, 255);
        for(int j=0; j<n; ++j) {
            blocks[j*16]=0xfc; blocks[j*16+1]=0xfd;
            for (int c=0; c<4; ++c) blocks[j*16+9+c*2]=(j*19+c*33)%256;
        }
        auto *pixels=shuttle_decode_astc(base+i,w,h,blocks.size(),blocks.data());
        assert(pixels);
        assert(shuttle_astc_strips(0,0,base+i,w,h,blocks.size(),blocks.data(),8192,start,upload)==1);
        assert(next_y==h && calls>1 && internal==(base==0x93b0 ? 0x1908 : 0x8c43));
        assert(!memcmp(output.data(),pixels,output.size()));
        free(pixels);
        assert(!shuttle_astc_strips(0,0,base+i,w,h,blocks.size()-1,blocks.data(),8192,start,upload));
    }
}
"""
        with tempfile.TemporaryDirectory() as temp:
            exe = Path(temp) / "test-strips.exe"
            subprocess.run([clang, "-std=c++17", "-I", decoder, "-I", ROOT, "-static",
                            decoder / "astc.cpp", "-x", "c++", "-", "-o", exe],
                           input=harness, text=True, check=True)
            subprocess.run([exe], check=True)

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
