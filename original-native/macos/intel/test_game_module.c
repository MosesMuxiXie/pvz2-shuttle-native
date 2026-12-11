/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "common/cpu/recompiler/snx_recompiler.h"
#include <stdio.h>
#include <string.h>

/* Exercise the same entry points the game's tl_x64_translate and guest call
   use. Test with an eight-byte guest so original game inputs stay local. */
int main(int argc, char **argv)
{
    if (argc != 2) return 1;
    unsigned char memory[0x1100] = {0};
    const unsigned char code[] = {0x00, 0x08, 0x01, 0x9b, 0xc0, 0x03, 0x5f, 0xd6}; /* madd; ret */
    memcpy(memory + 0x1000, code, sizeof(code));
    struct snx_recompiler *r = snx_recompiler_new(SNX_RECOMPILER_FLAG_LLVM);
    if (!r || snx_recompiler_set_cache(r, argv[1])) return 1;
    struct snx_code_range range = {.address=0x1000, .code=memory+0x1000, .size=sizeof(code)};
    uint64_t start = range.address;
    struct snx_recompiled *m = snx_recompile_ranges(r, &range, 1, &start, 1);
    if (!m) {
        fprintf(stderr, "Intel module translation: %s\n", snx_recompiler_error(r));
        return 1;
    }
    RtAPI runtime;
    snx_runtime_defaults(&runtime);
    CPU cpu = {.mem=memory, .rt=&runtime};
    cpu.x[0] = 7; cpu.x[1] = 6; cpu.x[2] = 5; cpu.x[30] = 0x2000;
    if (snx_recompiled_bind(m, &cpu)) return 1;
    snx_recompiled_run(m, &cpu, start, cpu.x[30]);
    int ok = cpu.x[0] == 47 && cpu.pc == 0x2000;
    snx_recompiled_free(m);
    snx_recompiler_free(r);
    return ok ? 0 : 1;
}
