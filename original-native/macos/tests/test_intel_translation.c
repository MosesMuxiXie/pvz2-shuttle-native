/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "common/cpu/aarch64/cpu.h"
#include <dlfcn.h>
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>

#if !defined(__APPLE__) || !defined(__x86_64__)
#error This probe executes a Darwin x86_64 module.
#endif

/* ScarletNX's private library descriptor from common/cpu/recompiler/library.c. */
typedef struct {
    uint32_t abi;
    uint32_t reserved;
    uint64_t count;
    const uint64_t *addresses;
    const GuestFn *functions;
    GuestFn interp;
    uint8_t *stale;
} Descriptor;

typedef const Descriptor *(*DescriptorFn)(void);
_Static_assert(SNX_ABI == 18 && sizeof(Descriptor) == 48, "Check the ScarletNX module contract");

static void unexpected_miss(CPU *cpu, uint64_t pc)
{
    (void)cpu;
    fprintf(stderr, "Unexpected guest dispatch at 0x%" PRIx64 "\n", pc);
    exit(EXIT_FAILURE);
}

int main(int argc, char **argv)
{
    if (argc != 2) {
        fprintf(stderr, "Usage: %s /path/to/translated.dylib\n", argv[0]);
        return EXIT_FAILURE;
    }
    void *handle = dlopen(argv[1], RTLD_NOW | RTLD_LOCAL);
    if (!handle) {
        fprintf(stderr, "dlopen: %s\n", dlerror());
        return EXIT_FAILURE;
    }
    DescriptorFn describe = (DescriptorFn)dlsym(handle, "snx_lib_module");
    if (!describe) {
        fprintf(stderr, "dlsym: %s\n", dlerror());
        return EXIT_FAILURE;
    }

    const uint64_t entry = 0x1000, return_pc = 0x2040;
    const Descriptor *module = describe();
    if (!module || module->abi != SNX_ABI || module->count != 1 ||
        !module->addresses || module->addresses[0] != entry ||
        !module->functions || !module->functions[0]) {
        fputs("Unexpected ScarletNX module descriptor\n", stderr);
        return EXIT_FAILURE;
    }

    static const RtAPI runtime = {.miss = unexpected_miss};
    const uint64_t cases[][4] = {{7, 6, 5, 47}, {123, 17, 8, 2099}, {0, 42, 15, 15}};
    for (size_t i = 0; i < sizeof cases / sizeof cases[0]; ++i) {
        CPU cpu = {.pc = entry, .rt = &runtime};
        cpu.x[0] = cases[i][0];
        cpu.x[1] = cases[i][1];
        cpu.x[2] = cases[i][2];
        cpu.x[30] = return_pc;
        module->functions[0](&cpu, module->addresses[0]);
        if (cpu.x[0] != cases[i][3] || cpu.pc != return_pc) {
            fprintf(stderr, "Guest case %zu: x0=%" PRIu64 ", pc=0x%" PRIx64 "\n",
                    i + 1, cpu.x[0], cpu.pc);
            return EXIT_FAILURE;
        }
        printf("ARM64 ELF guest case %zu on Darwin x86_64: x0=%" PRIu64 ", pc=0x%" PRIx64 "\n",
               i + 1, cpu.x[0], cpu.pc);
    }
    if (dlclose(handle) != 0) {
        fprintf(stderr, "dlclose: %s\n", dlerror());
        return EXIT_FAILURE;
    }
    return EXIT_SUCCESS;
}
