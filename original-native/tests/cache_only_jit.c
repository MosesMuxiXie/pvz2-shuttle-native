/* SPDX-License-Identifier: GPL-2.0-or-later */
#include <scarletnx/snx_recompiler.h>
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    unsigned traps;
} TestState;

static void trap(CPU *cpu, uint64_t pc, uint32_t instruction)
{
    TestState *state = (TestState *)cpu->thread;
    ++state->traps;
    fprintf(stderr, "Unexpected guest trap at 0x%" PRIx64 " (0x%08" PRIx32 ")\n", pc, instruction);
    cpu->pc = 0x2000;
}

static void svc(CPU *cpu, uint32_t immediate)
{
    trap(cpu, cpu->pc, immediate);
}

static unsigned char *read_file(const char *path, size_t *size)
{
    FILE *file = fopen(path, "rb");
    if (!file || fseek(file, 0, SEEK_END)) {
        if (file) fclose(file);
        return NULL;
    }
    long length = ftell(file);
    if (length < 0 || fseek(file, 0, SEEK_SET)) {
        fclose(file);
        return NULL;
    }
    unsigned char *data = (unsigned char *)malloc((size_t)length ? (size_t)length : 1);
    if (!data || fread(data, 1, (size_t)length, file) != (size_t)length) {
        free(data);
        fclose(file);
        return NULL;
    }
    fclose(file);
    *size = (size_t)length;
    return data;
}

static int same_file(const char *path, const unsigned char *expected, size_t expected_size)
{
    size_t size = 0;
    unsigned char *actual = read_file(path, &size);
    int same = actual && size == expected_size && !memcmp(actual, expected, size);
    free(actual);
    return same;
}

static void write_function(unsigned char *memory, unsigned immediate)
{
    /* movz x0, #immediate; ret */
    uint32_t movz = 0xd2800000u | ((immediate & 0xffffu) << 5);
    memory[0x1000] = (unsigned char)movz;
    memory[0x1001] = (unsigned char)(movz >> 8);
    memory[0x1002] = (unsigned char)(movz >> 16);
    memory[0x1003] = (unsigned char)(movz >> 24);
}

int main(int argc, char **argv)
{
    if (argc != 3 || (strcmp(argv[2], "warm") && strcmp(argv[2], "cache-only") &&
                      strcmp(argv[2], "cache-miss"))) {
        fprintf(stderr, "usage: %s CACHE_DIR warm|cache-only|cache-miss\n", argv[0]);
        return 2;
    }
    const int read_only = strcmp(argv[2], "warm") != 0;
    size_t cache_size = strlen(argv[1]) + sizeof("/library-jit.cache");
    char *cache_file = (char *)malloc(cache_size);
    if (!cache_file) return 1;
    snprintf(cache_file, cache_size, "%s/library-jit.cache", argv[1]);
    size_t original_cache_size = 0;
    unsigned char *original_cache = NULL;
    if (read_only) {
        original_cache = read_file(cache_file, &original_cache_size);
        if (!original_cache || !original_cache_size) {
            fprintf(stderr, "missing prebuilt JIT cache: %s\n", cache_file);
            free(original_cache);
            free(cache_file);
            return 1;
        }
    }

    unsigned char memory[0x1100] = {0};
    const unsigned char original[] = {0x00, 0x08, 0x01, 0x9b, 0xc0, 0x03, 0x5f, 0xd6};
    memcpy(memory + 0x1000, original, sizeof(original));
    struct snx_recompiler *recompiler = snx_recompiler_new(SNX_RECOMPILER_FLAG_LLVM);
    if (!recompiler || snx_recompiler_set_cache(recompiler, argv[1])) {
        fprintf(stderr, "recompiler cache setup failed: %s\n",
                recompiler ? snx_recompiler_error(recompiler) : "no recompiler");
        free(original_cache);
        free(cache_file);
        return 1;
    }
    snx_recompiler_set_live_code(recompiler, 1);
    snx_recompiler_set_hook_direct_calls(recompiler, 1);
    if (snx_recompiler_set_cache_only(recompiler, read_only)) {
        fputs("could not configure cache-only mode\n", stderr);
        snx_recompiler_free(recompiler);
        free(original_cache);
        free(cache_file);
        return 1;
    }

    struct snx_code_range range = {.address = 0x1000, .code = memory + 0x1000, .size = sizeof(original)};
    uint64_t entry = range.address;
    struct snx_recompiled *module = snx_recompile_ranges(recompiler, &range, 1, &entry, 1);
    if (!module) {
        fprintf(stderr, "module load failed: %s\n", snx_recompiler_error(recompiler));
        snx_recompiler_free(recompiler);
        free(original_cache);
        free(cache_file);
        return 1;
    }

    TestState state = {0};
    RtAPI runtime;
    snx_runtime_defaults(&runtime);
    runtime.svc = svc;
    runtime.undef = trap;
    runtime.brk = trap;
    CPU cpu = {.mem = memory, .rt = &runtime, .thread = &state};
    cpu.x[0] = 7;
    cpu.x[1] = 6;
    cpu.x[2] = 5;
    cpu.x[30] = 0x2000;
    if (snx_recompiled_bind(module, &cpu)) {
        fputs("could not bind the test CPU\n", stderr);
        snx_recompiled_free(module);
        snx_recompiler_free(recompiler);
        free(original_cache);
        free(cache_file);
        return 1;
    }
    snx_recompiled_call(module, &cpu, entry);
    if (cpu.x[0] != 47 || state.traps) {
        fprintf(stderr, "initial cached function returned %" PRIu64 " after %u trap(s)\n", cpu.x[0], state.traps);
        return 1;
    }

    unsigned requested = !strcmp(argv[2], "cache-miss") ? 100u : 99u;
    write_function(memory, requested);
    size_t retired = snx_recompiled_invalidate(module, entry, 4, NULL, NULL);
    if (!retired) {
        fputs("modified function was not invalidated\n", stderr);
        return 1;
    }
    size_t missing, resolved;
    uint64_t first;
    int prepared = snx_recompiled_prepare_changed(module, &missing, &resolved, &first);
    if (!missing || state.traps || cpu.x[0] != 47 ||
        (!strcmp(argv[2], "cache-miss") ? (!prepared || first != entry || resolved) :
                                          (prepared || first || !resolved))) {
        fprintf(stderr, "post-init check: rc=%d slots=%zu lookups=%zu first=%" PRIx64 "\n",
                prepared, missing, resolved, first);
        return 1;
    }
    if (!prepared && (snx_recompiled_prepare_changed(module, &missing, &resolved, &first) ||
                      missing || resolved || first)) {
        fputs("second post-init check should have no work\n", stderr);
        return 1;
    }
    state.traps = 0;
    cpu.x[0] = 0;
    cpu.x[30] = 0x2000;
    snx_recompiled_call(module, &cpu, entry);

    int failed = 0;
    if (!strcmp(argv[2], "cache-miss")) {
        if (state.traps != 1) {
            fprintf(stderr, "uncovered code should fail closed, saw %u trap(s)\n", state.traps);
            failed = 1;
        }
    } else if (state.traps || cpu.x[0] != 99) {
        fprintf(stderr, "precompiled variant returned %" PRIu64 " after %u trap(s)\n", cpu.x[0], state.traps);
        failed = 1;
    }

    snx_recompiled_free(module);
    snx_recompiler_free(recompiler);
    if (!failed && read_only && !same_file(cache_file, original_cache, original_cache_size)) {
        fputs("cache-only execution modified library-jit.cache\n", stderr);
        failed = 1;
    }
    if (!failed && !read_only) {
        size_t size = 0;
        unsigned char *written = read_file(cache_file, &size);
        if (!written || !size) {
            fputs("warm execution did not create a JIT cache\n", stderr);
            failed = 1;
        }
        free(written);
    }
    printf("%s: %s\n", argv[2], failed ? "failed" : "passed");
    free(original_cache);
    free(cache_file);
    return failed;
}
