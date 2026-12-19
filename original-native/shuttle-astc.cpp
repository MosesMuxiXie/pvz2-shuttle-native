/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "astc.h"
#include <cstddef>
#include <cstdlib>
#include <limits>

#ifdef _WIN32
// EGL is compiled with win-compat.h, which maps free to tl_free. That allocator
// reads a header before the pixels, which is invalid for a raw CRT allocation.
extern "C" void *tl_malloc(size_t);
#endif

// GLES orders its linear and sRGB ASTC formats by the same block footprints.
static constexpr unsigned char footprint[][2] = {
        {4,4}, {5,4}, {5,5}, {6,5}, {6,6}, {8,5}, {8,6}, {8,8},
        {10,5}, {10,6}, {10,8}, {10,10}, {12,10}, {12,12}
    };

static void decode_pixels(const void *blocks, size_t w, size_t h, size_t bw, size_t bh, uint32_t *pixels)
{
    decode_astc(static_cast<const uint8_t *>(blocks), w, h, bw, bh, pixels);
    for (size_t i = 0; i < w * h; ++i) {
        const uint32_t bgra = pixels[i];
        pixels[i] = (bgra & 0xff00ff00u) | ((bgra & 0xffu) << 16) | ((bgra >> 16) & 0xffu);
    }
}

extern "C" unsigned char *shuttle_decode_astc(unsigned format, int width, int height,
                                               int size, const void *blocks)
{
    const unsigned index = format >= 0x93d0 ? format - 0x93d0 : format - 0x93b0;
    if (index >= 14 || !blocks || width <= 0 || height <= 0 || size <= 0) return nullptr;
    const size_t bw = footprint[index][0], bh = footprint[index][1];
    const size_t w = width, h = height;
    if (((w + bw - 1) / bw) * ((h + bh - 1) / bh) * 16 != static_cast<size_t>(size) ||
        w > std::numeric_limits<size_t>::max() / h / 4) return nullptr;
#ifdef _WIN32
    auto *pixels = static_cast<uint32_t *>(tl_malloc(w * h * 4));
#else
    auto *pixels = static_cast<uint32_t *>(std::malloc(w * h * 4));
#endif
    if (!pixels) return nullptr;
    decode_pixels(blocks, w, h, bw, bh, pixels);
    return reinterpret_cast<unsigned char *>(pixels);
}

// A strip always begins at a whole ASTC block row, even for non-power-of-two
// atlases. Allocate before GL storage so allocation failure leaves it untouched.
using TextureImage = void (*)(unsigned, int, int, int, int, int, unsigned, unsigned, const void *);
using TexturePart = void (*)(unsigned, int, int, int, int, int, unsigned, unsigned, const void *);
extern "C" int shuttle_astc_strips(unsigned t, int l, unsigned f, int width, int height, int size,
                                  const void *blocks, size_t budget, TextureImage image, TexturePart part)
{
    const unsigned index = f >= 0x93d0 ? f - 0x93d0 : f - 0x93b0;
    if (index >= 14 || !blocks || !image || !part || width <= 0 || height <= 0 ||
        width > 32768 || height > 32768 || size <= 0) return 0;
    const size_t bw = footprint[index][0], bh = footprint[index][1];
    const size_t w = width, h = height, pitch = ((w + bw - 1) / bw) * 16;
    if (((h + bh - 1) / bh) * pitch != static_cast<size_t>(size) || w * h * 4 <= budget) return 0;
    const size_t rows = budget / (w * 4 * bh) * bh;
    if (!rows) return 0;
    auto *pixels = static_cast<uint32_t *>(std::malloc(w * rows * 4));
    if (!pixels) return -1;
    image(t, l, f >= 0x93d0 ? 0x8c43 : 0x1908, width, height, 0, 0x1908, 0x1401, nullptr);
    for (size_t y = 0; y < h; y += rows) {
        const size_t count = h - y < rows ? h - y : rows;
        decode_pixels(static_cast<const uint8_t *>(blocks) + y / bh * pitch, w, count, bw, bh, pixels);
        part(t, l, 0, y, w, count, 0x1908, 0x1401, pixels);
    }
    std::free(pixels);
    return 1;
}
