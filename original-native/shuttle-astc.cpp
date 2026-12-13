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
extern "C" unsigned char *shuttle_decode_astc(unsigned format, int width, int height,
                                                int size, const void *blocks)
{
    static constexpr unsigned char footprint[][2] = {
        {4,4}, {5,4}, {5,5}, {6,5}, {6,6}, {8,5}, {8,6}, {8,8},
        {10,5}, {10,6}, {10,8}, {10,10}, {12,10}, {12,12}
    };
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
    decode_astc(static_cast<const uint8_t *>(blocks), width, height, bw, bh, pixels);
    for (size_t i = 0; i < w * h; ++i) {
        const uint32_t bgra = pixels[i];
        pixels[i] = (bgra & 0xff00ff00u) | ((bgra & 0xffu) << 16) | ((bgra >> 16) & 0xffu);
    }
    return reinterpret_cast<unsigned char *>(pixels);
}
