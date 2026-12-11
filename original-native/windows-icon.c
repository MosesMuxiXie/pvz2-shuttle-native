/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "windows-icon.h"
#include "husk-tl-internal.h"
#include "webp/decode.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>

#define ICON_SIZE 192
#define ICON_DATA_LIMIT (64 * 1024)

#pragma pack(push, 1)
struct icon_header {
    WORD reserved, type, count;
};

struct icon_entry {
    BYTE width, height, colors, reserved;
    WORD planes, bits;
    DWORD length, offset;
};
#pragma pack(pop)

static BOOL write_bytes(HANDLE file, const void *bytes, DWORD size)
{
    DWORD written;
    return WriteFile(file, bytes, size, &written, NULL) && written == size;
}

static BOOL write_icon(HANDLE file, const uint8_t *webp, size_t length)
{
    const unsigned sizes[] = {16, 20, 24, 32, 40, 48, 64, 96, 128, ICON_SIZE};
    struct icon_entry entries[ARRAYSIZE(sizes)] = {0};
    const struct icon_header header = {.type = 1, .count = ARRAYSIZE(entries)};
    DWORD offset = sizeof(header) + sizeof(entries);
    for (unsigned i = 0; i < ARRAYSIZE(entries); ++i) {
        unsigned size = sizes[i];
        unsigned mask_stride = ((size + 31) / 32) * 4;
        DWORD image_size = sizeof(BITMAPINFOHEADER) + size * (size * 4 + mask_stride);
        entries[i] = (struct icon_entry){.width = size, .height = size, .planes = 1, .bits = 32,
                                         .length = image_size, .offset = offset};
        offset += image_size;
    }
    if (!write_bytes(file, &header, sizeof(header)) || !write_bytes(file, entries, sizeof(entries)))
        return FALSE;

    uint8_t pixels[ICON_SIZE * ICON_SIZE * 4];
    uint8_t masks[ICON_SIZE * (ICON_SIZE / 8)];
    for (unsigned i = 0; i < ARRAYSIZE(entries); ++i) {
        unsigned size = sizes[i];
        unsigned row_bytes = size * 4;
        unsigned mask_stride = ((size + 31) / 32) * 4;
        WebPDecoderConfig decoder;
        if (!WebPInitDecoderConfig(&decoder)) return FALSE;
        decoder.options.use_scaling = size != ICON_SIZE;
        decoder.options.scaled_width = size;
        decoder.options.scaled_height = size;
        decoder.options.flip = 1;    /* Windows stores the icon rows bottom-up. */
        decoder.output.colorspace = MODE_BGRA;
        decoder.output.is_external_memory = 1;
        decoder.output.u.RGBA.rgba = pixels;
        decoder.output.u.RGBA.stride = row_bytes;
        decoder.output.u.RGBA.size = row_bytes * size;
        VP8StatusCode status = WebPDecode(webp, length, &decoder);
        WebPFreeDecBuffer(&decoder.output);
        if (status != VP8_STATUS_OK) return FALSE;

        memset(masks, 0, mask_stride * size);
        for (unsigned y = 0; y < size; ++y) {
            for (unsigned x = 0; x < size; ++x) {
                if (!pixels[y * row_bytes + x * 4 + 3])
                    masks[y * mask_stride + x / 8] |= 0x80 >> (x % 8);
            }
        }
        BITMAPINFOHEADER dib = {.biSize = sizeof(dib), .biWidth = size, .biHeight = size * 2,
                                .biPlanes = 1, .biBitCount = 32};
        if (!write_bytes(file, &dib, sizeof(dib)) || !write_bytes(file, pixels, row_bytes * size) ||
            !write_bytes(file, masks, mask_stride * size)) return FALSE;
    }
    return TRUE;
}

int shuttle_write_app_icon(void)
{
    tl_zip apk;
    if (!tl_zip_open(&apk, "shuttle.apk", NULL, 0)) return 1;
    const tl_zip_entry *entry = tl_zip_find(&apk, "res/mipmap-xxxhdpi/pvz2_icon.webp");
    const uint8_t *webp = NULL;
    size_t length;
    bool owned = false;
    int width, height;
    BOOL ok = entry && tl_zip_data(&apk, entry, ICON_DATA_LIMIT, &webp, &length, &owned, NULL, 0) &&
              WebPGetInfo(webp, length, &width, &height) && width == ICON_SIZE && height == ICON_SIZE;

    wchar_t path[32768], temporary[MAX_PATH];
    DWORD path_length = GetFullPathNameW(SHUTTLE_ICON_FILE, ARRAYSIZE(path), path, NULL);
    if (ok && path_length && path_length < ARRAYSIZE(path) && GetTempFileNameW(L".", L"shu", 0, temporary)) {
        HANDLE file = CreateFileW(temporary, GENERIC_WRITE, 0, NULL, TRUNCATE_EXISTING,
                                  FILE_ATTRIBUTE_NORMAL, NULL);
        ok = file != INVALID_HANDLE_VALUE;
        if (ok) {
            ok = write_icon(file, webp, length);
            if (!CloseHandle(file)) ok = FALSE;
        }
        if (ok) ok = MoveFileExW(temporary, path, MOVEFILE_REPLACE_EXISTING);
        if (!ok) DeleteFileW(temporary);
    } else {
        ok = FALSE;
    }
    if (owned) free((void *)webp);
    tl_zip_close(&apk);
    if (!ok) fputs("Could not generate shuttle.ico from the original Android launcher image.\n", stderr);
    return ok ? 0 : 1;
}
