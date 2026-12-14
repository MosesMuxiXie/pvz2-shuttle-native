/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef SHUTTLE_CORE_INIT_H
#define SHUTTLE_CORE_INIT_H
#include <stdint.h>
#include <stddef.h>

/* Offsets are only valid for the verified 26.11.1 pair. */
#define SHUTTLE_CORE_SHA "0083d72b1fde41f284a5c42ef3a86ac2c5f1f6820d544df5f340729de05b0c19"
#define SHUTTLE_GAME_SHA "3529dd6cdd3a3b92187cc8584c42903106f20083a43f6d6311713f43a4cff944"
enum { CORE_CTOR = 40, CORE_ENTRY = 0x1b633c, CORE_SLOT = 0x514388,
       CORE_GUARD = 0x514390, GAME_LIST = 0x28cbf48 };

static inline const char *core_check_layout(uintptr_t base, uint64_t array, size_t bytes,
                                            uint64_t entry, int writable)
{
    if (!base || array != 0x511080 || bytes != 255 * 8) return "unexpected .init_array";
    if (!writable) return "global or list head outside writable segment";
    if (entry != base + CORE_ENTRY) return "constructor 40 relocation mismatch";
    return NULL;
}

static inline const char *core_check_state(uint64_t slot, uint8_t guard, uintptr_t expected)
{
    if (!(guard & 1)) return "constructor 40 did not complete";
    if (!slot) return "null list head pointer";
    if (slot != expected) return "unexpected list head pointer";
    return NULL;
}
#endif
