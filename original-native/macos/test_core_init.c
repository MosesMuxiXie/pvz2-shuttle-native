/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "core-init.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
int main(void)
{
    uintptr_t base = 0x100000000ULL, target = 0x200000000ULL + GAME_LIST;
    assert(!core_check_layout(base, 0x511080, 2040, base + CORE_ENTRY, 1));
    assert(core_check_layout(base, 0x511080, 2040, 0, 1));
    assert(strstr(core_check_layout(base, 0x511080, 2040, 0, 0), "writable segment"));
    assert(core_check_layout(base, 0x511080, 320, base + CORE_ENTRY, 1));
    assert(core_check_state(0, 1, target));
    assert(core_check_state(target, 0, target));
    assert(core_check_state(target + 8, 1, target));
    assert(!core_check_state(target, 1, target));
    puts("Intel core: relocation, writable ranges, guard, null and overwritten pointers checked");
}
