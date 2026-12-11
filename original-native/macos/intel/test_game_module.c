/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "common/cpu/recompiler/snx_recompiler.h"
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void unexpected_trap(CPU *cpu, uint64_t pc, uint32_t instruction)
{
    (void)cpu;
    fprintf(stderr, "Unexpected guest trap at 0x%" PRIx64 " (0x%" PRIx32 ")\n", pc, instruction);
    exit(EXIT_FAILURE);
}

static void unexpected_svc(CPU *cpu, uint32_t immediate)
{
    unexpected_trap(cpu, cpu->pc, immediate);
}

static void record_compilation(void *compiled, unsigned long long weight_done, unsigned long long weight_total,
                               unsigned long long functions_done, unsigned long long functions_total)
{
    (void)weight_done;
    (void)weight_total;
    (void)functions_done;
    (void)functions_total;
    *(int *)compiled = 1;
}

/* Exercise the same entry points the game's tl_x64_translate and guest call
   use. Test with an eight-byte guest so original game inputs stay local. */
int main(int argc, char **argv)
{
    if (argc != 3 || (strcmp(argv[2], "cold") && strcmp(argv[2], "warm"))) {
        fprintf(stderr, "Usage: %s CACHE_DIR cold|warm\n", argv[0]);
        return 1;
    }
    unsigned char memory[0x1100] = {0};
    const unsigned char code[] = {0x00, 0x08, 0x01, 0x9b, 0xc0, 0x03, 0x5f, 0xd6}; /* madd; ret */
    memcpy(memory + 0x1000, code, sizeof(code));
    struct snx_recompiler *r = snx_recompiler_new(SNX_RECOMPILER_FLAG_LLVM);
    if (!r || snx_recompiler_set_cache(r, argv[1])) {
        fprintf(stderr, "Intel module cache: %s\n", r ? snx_recompiler_error(r) : "no recompiler");
        return 1;
    }
    int compiled = 0;
    snx_recompiler_set_progress(r, record_compilation, &compiled);
    struct snx_code_range range = {.address=0x1000, .code=memory+0x1000, .size=sizeof(code)};
    uint64_t start = range.address;
    struct snx_recompiled *m = snx_recompile_ranges(r, &range, 1, &start, 1);
    if (!m) {
        fprintf(stderr, "Intel module translation: %s\n", snx_recompiler_error(r));
        return 1;
    }
    RtAPI runtime;
    snx_runtime_defaults(&runtime);
    runtime.svc = unexpected_svc;
    runtime.undef = unexpected_trap;
    runtime.brk = unexpected_trap;
    CPU cpu = {.mem=memory, .rt=&runtime};
    cpu.x[0] = 7; cpu.x[1] = 6; cpu.x[2] = 5; cpu.x[30] = 0x2000;
    if (snx_recompiled_bind(m, &cpu)) {
        fputs("Could not bind the test CPU to the Intel module\n", stderr);
        return 1;
    }
    snx_recompiled_call(m, &cpu, start);
    snx_recompiled_free(m);
    snx_recompiler_free(r);
    printf("%s cache: %s, x0=%" PRIu64 ", pc=0x%" PRIx64 "\n", argv[2],
           compiled ? "compiled module" : "loaded cached module", cpu.x[0], cpu.pc);
    return cpu.x[0] != 47 || cpu.pc != 0x2000 || compiled != (strcmp(argv[2], "cold") == 0);
}
