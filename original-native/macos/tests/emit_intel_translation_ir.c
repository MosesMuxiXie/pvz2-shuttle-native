/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "common/cpu/recompiler/snx_recompiler.h"
#include <stdio.h>
#include <stdlib.h>

int main(int argc, char **argv)
{
    if (argc != 3) {
        fprintf(stderr, "Usage: %s guest.text output-ir-dir\n", argv[0]);
        return EXIT_FAILURE;
    }
    FILE *text = fopen(argv[1], "rb");
    if (!text) {
        perror(argv[1]);
        return EXIT_FAILURE;
    }
    uint8_t bytes[9];
    size_t size = fread(bytes, 1, sizeof bytes, text);
    int read_error = ferror(text);
    fclose(text);
    if (read_error || size != 8) {
        fputs("Expected 8 bytes of synthetic AArch64 code\n", stderr);
        return EXIT_FAILURE;
    }

    struct snx_recompiler *recompiler = snx_recompiler_new(SNX_RECOMPILER_FLAG_LLVM);
    if (!recompiler) {
        fputs("Could not initialize the ScarletNX recompiler\n", stderr);
        return EXIT_FAILURE;
    }
    struct snx_recompiled *module = NULL;
    if (!snx_recompiler_set_a64_target(recompiler, SNX_RECOMPILER_A64_ANDROID) &&
        !snx_recompiler_set_keep_ir(recompiler, argv[2])) {
        module = snx_recompile(recompiler, 0x1000, bytes, size);
    }
    if (!module) {
        fprintf(stderr, "ScarletNX failed: %s\n", snx_recompiler_error(recompiler));
        snx_recompiler_free(recompiler);
        return EXIT_FAILURE;
    }
    snx_recompiled_free(module);
    snx_recompiler_free(recompiler);
    return EXIT_SUCCESS;
}
