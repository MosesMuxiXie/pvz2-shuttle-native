/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef SHUTTLE_OBB_UPGRADE_H
#define SHUTTLE_OBB_UPGRADE_H
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

static int copy_obb_range(FILE *source, FILE *dest, uint32_t length, unsigned char *buffer)
{
    while (length) {
        size_t n = length > 1048576 ? 1048576 : length;
        if (fread(buffer, 1, n, source) != n || fwrite(buffer, 1, n, dest) != n) return 0;
        length -= (uint32_t)n;
    }
    return 1;
}

/* Inputs are selected by SHA-256. Callers verify the finished temporary
 * file before installation. All supported platforms are little-endian. */
static int upgrade_obb(FILE *source, FILE *delta, FILE *dest)
{
    uint32_t remaining = 2096463872;
    unsigned char *buffer = malloc(1048576);
    if (!buffer) return 0;
    int ok = 1;
    for (int i = 0; i < 6; ++i) {
        uint32_t fields[3];
        if (fread(fields, sizeof fields, 1, delta) != 1 ||
            fields[0] > remaining || fields[2] > remaining - fields[0] ||
            fields[1] > 2095579136 || fields[2] > 2095579136 - fields[1] ||
            fseek(source, (long)fields[1], SEEK_SET) != 0 ||
            !copy_obb_range(delta, dest, fields[0], buffer) ||
            !copy_obb_range(source, dest, fields[2], buffer)) {
            ok = 0;
            break;
        }
        remaining -= fields[0] + fields[2];
    }
    free(buffer);
    return ok && !remaining && fgetc(delta) == EOF && !ferror(delta);
}
#endif
