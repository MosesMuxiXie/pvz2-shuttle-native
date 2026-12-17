/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Use ordinary buffers instead of loading the game. Only the fake guest may
 * mark a drop as in flight. All requests are counted independently of logs. */
#include <assert.h>
#include <stdarg.h>
#include <stdatomic.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

typedef unsigned char tl_lib;
static uint8_t image[0x28ebd28], code[0x2000000], app[0x810], board[0x6c8];
static uint8_t manager[0xe8], pauses[0x20], drops[10][0x98];
static struct { atomic_bool paused, in_background; } P;
static bool typing, invalid_ref, fail_request;
static unsigned cursor, calls, requests, releases, destroyed;
static char message[512];

static void store64(uint8_t *p, uintptr_t v) { memcpy(p, &v, sizeof v); }
static void store32(uint8_t *p, uint32_t v) { memcpy(p, &v, sizeof v); }
static bool tl_pvz2_keyboard_showing(void) { return typing; }
static tl_lib *tl_ld_find_lib(const char *name) {
    assert(!strcmp(name, "libPVZ2.so"));
    return image;
}
static void *tl_ld_lib_writable(tl_lib *lib) { return lib; }
static uint8_t *tl_ld_lib_base(tl_lib *lib) { assert(lib == image); return code; }
static bool guest_read(uintptr_t addr, void *out, size_t size) {
    memcpy(out, (const void *)addr, size);
    return true;
}
static void tl_log_line(const char *fmt, ...) {
    va_list args;
    va_start(args, fmt);
    vsnprintf(message, sizeof message, fmt, args);
    va_end(args);
}
static uint64_t guest_call2(uint8_t *, uintptr_t, uintptr_t, bool *);
static void guest_call_x8(uint8_t *, uintptr_t, uintptr_t, void *, bool *);

#include "collect.inc"

static void guest_call_x8(uint8_t *fn, uintptr_t a, uintptr_t b, void *out, bool *ok) {
    ++calls;
    *ok = true;
    switch (fn - code) {
    case DROP_ITERATOR: assert(!a && b == DROP_POOL); cursor = 0; break;
    case DROP_REFERENCE: *(uint64_t *)out = cursor + 1; break;
    case DROP_RESOLVE:
        assert(a == 1 && *(uint64_t *)b == cursor + 1);
        *(uint64_t *)out = invalid_ref ? 0 : cursor + 1;
        break;
    default: assert(false);
    }
}

static uint64_t guest_call2(uint8_t *fn, uintptr_t a, uintptr_t b, bool *ok) {
    ++calls;
    *ok = true;
    switch (fn - code) {
    case DROP_REGISTRY: return 1;
    case DROP_FIND_POOL: assert(a == 1 && b == DROP_POOL); return 2;
    case DROP_HAS_NEXT: return cursor < 10;
    case DROP_IS_NULL: return *(uint64_t *)a == 0;
    case DROP_TYPE: return DROP_POOL;
    case DROP_ITEM: assert(a == 2 && *(uint64_t *)b == cursor + 1); return (uintptr_t)drops[cursor];
    case DROP_RELEASE: ++releases; return 0;
    case DROP_SUN_VALUE: assert(cursor == 0); return 75;
    case DROP_REQUEST:
        assert(cursor < 5 && a == (uintptr_t)drops[cursor]);
        if (fail_request) { *ok = false; return 0; }
        ++requests;
        store32(drops[cursor] + 0x90, 1);
        return 0;
    case DROP_NEXT: ++cursor; return 0;
    case DROP_DESTROY: ++destroyed; return 0;
    default: assert(false); return 0;
    }
}

static void setup(void) {
    const uint8_t build_id[] = {0xbc,0xc7,0x2b,0xa9,0x02,0x16,0x8d,0xfa,0x93,0x0c,
                                0x3e,0x5f,0x21,0xad,0x11,0x52,0x49,0xa7,0x60,0x46};
    memcpy(image + 0x2e0, build_id, sizeof build_id);
    store64(image + 0x28ebd20, (uintptr_t)app);
    store64(app + 0x808, (uintptr_t)board);
    store64(board, (uintptr_t)image + 0x26dade0);
    store32(board + 0xe0, 5);
    store32(board + 0x17c, 50);
    store64(board + 0x6c0, (uintptr_t)pauses);
    store64(board + 0x20, (uintptr_t)manager);
    store64(image + 0x26af978 + 0x1a8, (uintptr_t)code + DROP_REQUEST);
    const uint32_t types[] = {0x26af978, 0x26ce8f8, 0x26b4188, 0x273a1f8, 0x2816e88, 0x1234};
    for (unsigned i = 0; i < 10; ++i)
        store64(drops[i], (uintptr_t)image + types[i < 6 ? i : 0]);
    store32(drops[6] + 0x88, 0x10);
    store32(drops[7] + 0x88, 0x40);
    store32(drops[8] + 0x88, 0x80);
    store32(drops[9] + 0x90, 1);
}

int main(int argc, char **argv) {
    assert(argc == 2);
    setup();
    if (!strcmp(argv[1], "drops")) {
        guest_collect_sun();
        assert(requests == 5 && releases == 20 && destroyed == 1);
        assert(strstr(message, "sun before=50; requested 1 sun(s), value=75, 1 coin(s), 1 gem(s), 1 plant food, 1 sprout(s)"));
        guest_collect_sun();
        assert(requests == 5 && releases == 40 && destroyed == 2);
        assert(strstr(message, "requested 0 sun(s), value=0, 0 coin(s), 0 gem(s), 0 plant food, 0 sprout(s)"));
    } else if (!strcmp(argv[1], "inactive")) {
        P.paused = true; guest_collect_sun(); P.paused = false;
        P.in_background = true; guest_collect_sun(); P.in_background = false;
        typing = true; guest_collect_sun(); typing = false;
        store64(pauses + 0x18, 1); guest_collect_sun(); store64(pauses + 0x18, 0);
        store64(manager + 0xe0, 1); guest_collect_sun(); store64(manager + 0xe0, 0);
        store32(board + 0xe0, 4); guest_collect_sun(); store32(board + 0xe0, 5);
        image[0x2e0] ^= 1; guest_collect_sun(); image[0x2e0] ^= 1;
        store64(image + 0x26af978 + 0x1a8, 0); guest_collect_sun();
        assert(!calls && !requests && strstr(message, "unexpected collect handler"));
    } else {
        assert(!strcmp(argv[1], "failure"));
        invalid_ref = true;
        guest_collect_sun();
        assert(!requests && releases == 20 && destroyed == 1);
        invalid_ref = false;
        fail_request = true;
        guest_collect_sun();
        assert(!requests && releases == 22 && destroyed == 2);
        assert(strstr(message, "stopped: native state unavailable"));
    }
    return 0;
}
