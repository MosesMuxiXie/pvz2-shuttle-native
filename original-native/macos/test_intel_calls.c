/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "intel-calls.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

#ifdef SHUTTLE_TEST_IMPORTS
/* Exercise the actual Darwin rows even when running the ABI test on Windows. */
static const struct { const char *name, *sig; } imports[] = {
#ifndef __APPLE__
#define __APPLE__ 1
#include "sigs-tables.inc"
#undef __APPLE__
#else
#include "sigs-tables.inc"
#endif
};

static const char *signature(const char *name)
{
    for (size_t i = 0; i < sizeof(imports) / sizeof(imports[0]); ++i)
        if (!strcmp(imports[i].name, name)) return imports[i].sig;
    return "";
}

static const char path[] = "startup";
static int SHUTTLE_SYSV probe_open(const char *file, int flags, unsigned mode)
{
    return file == path && flags == 4 && mode == 0600;
}

static int check_imports(void)
{
    uint64_t args[] = {(uintptr_t)path, 4, 0600}, fp[2];
    const char *sig = signature("open");
    return *sig && shuttle_intel_call((void *)probe_open, sig, args, fp) == 1 &&
           !strcmp(signature("fcntl"), "iiil") && !strcmp(signature("ioctl"), "iill") &&
           !strcmp(signature("syscall"), "llllllll");
}
#endif

static uint64_t bits(double x)
{
    uint64_t value;
    memcpy(&value, &x, sizeof(value));
    return value;
}

#define MIXED_ARGS int i1, double d1, int i2, double d2, int i3, double d3, \
                   int i4, double d4, int i5, double d5, int i6, double d6, \
                   int i7, double d7, double d8, double d9, int i8
#define MIXED_VALUES 1, 0.5, 2, 1.5, 3, 2.5, 4, 3.5, 5, 4.5, 6, 5.5, 7, 6.5, 7.5, 8.5, 8
static const char mixed_signature[] = "didididididididddi";

static double SHUTTLE_SYSV mixed(MIXED_ARGS)
{
    assert(i1 == 1 && i2 == 2 && i3 == 3 && i4 == 4 && i5 == 5 && i6 == 6 && i7 == 7 && i8 == 8);
    assert(d1 == 0.5 && d2 == 1.5 && d3 == 2.5 && d4 == 3.5 && d5 == 4.5 && d6 == 5.5);
    assert(d7 == 6.5 && d8 == 7.5 && d9 == 8.5);
    return 17.25;
}

static uint64_t slots[17];
uint64_t tl_guest_callv(uint64_t pc, const char *sig, const uint64_t *args)
{
    if (pc == 178) {
        assert(strcmp(sig, "lll") == 0 && args[0] == 13 && args[1] == 29);
        return UINT64_C(0xfedcba9876543210);
    }
    assert(pc == 177 && strcmp(sig, mixed_signature) == 0);
    assert(memcmp(args, slots, sizeof(slots)) == 0);
    return bits(36.75);
}

typedef double (SHUTTLE_SYSV *mixed_fn)(MIXED_ARGS);
typedef uint64_t (SHUTTLE_SYSV *integer_fn)(uint64_t, uint64_t);
static uint64_t SHUTTLE_SYSV call_function(uint64_t a, integer_fn fn, uint64_t b)
{
    return fn(a, b);
}

typedef uint64_t vector_pair __attribute__((vector_size(16)));
static vector_pair SHUTTLE_SYSV vector_result(uint64_t *first, uint64_t second)
{
    return (vector_pair){*first, second};
}

int main(void)
{
#ifdef SHUTTLE_TEST_IMPORTS
    if (!check_imports()) {
        fputs("Darwin file or syscall argument forwarding failed.\n", stderr);
        return 1;
    }
#endif
    unsigned n = 0;
    for (unsigned i = 1; i <= 7; ++i) {
        slots[n++] = i;
        slots[n++] = bits(i - 0.5);
    }
    slots[n++] = bits(7.5);
    slots[n++] = bits(8.5);
    slots[n++] = 8;
    uint64_t fp[2] = {0};
    shuttle_intel_call((void *)mixed, mixed_signature, slots, fp);
    assert(fp[0] == bits(17.25));
    mixed_fn callback = (mixed_fn)tl_x64_host_fn(177, mixed_signature);
    assert(callback && callback(MIXED_VALUES) == 36.75);
    assert((void *)callback == tl_x64_host_fn(177, mixed_signature));
    assert(tl_x64_host_fn((uintptr_t)callback, mixed_signature) == NULL);
    assert(tl_x64_host_fn(0, mixed_signature) == NULL);
    uint64_t nested[] = {13, (uintptr_t)tl_x64_host_fn(178, "lll"), 29};
    assert(shuttle_intel_call((void *)call_function, "llF{lll}l", nested, fp)
           == UINT64_C(0xfedcba9876543210));
    uint64_t first = UINT64_C(0xabcdef0187654321);
    uint64_t vector_slots[] = {(uintptr_t)&first, UINT64_C(0xdeadbeef76543210)};
    shuttle_intel_call((void *)vector_result, "qll", vector_slots, fp);
    assert(fp[0] == first && fp[1] == vector_slots[1]);
    puts("Intel ABI passed mixed register/stack arguments, floating return and callback checks.");
    return 0;
}
