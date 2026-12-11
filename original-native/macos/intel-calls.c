/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "intel-calls.h"
#include <pthread.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>

enum { MAX_ARGS = 24, MAX_CALLBACKS = 4096, CALLBACK_STRIDE = 8 };
struct registers {
    uint64_t integer[6];
    uint64_t floating[8];
};
_Static_assert(offsetof(struct registers, floating) == 48, "intel-calls.S register layout");

extern uint64_t SHUTTLE_SYSV shuttle_intel_invoke(void *host, const struct registers *registers,
    const uint64_t *stack, size_t count, uint64_t fp_result[2]);
extern uint64_t tl_guest_callv(uint64_t guest, const char *sig, const uint64_t *args);
extern const char shuttle_intel_callbacks[];

/* F{...} occupies one integer slot. Upstream gather() has already wrapped the
   guest function and replaced it with a host-callable pointer on the way in. */
static const char *next_arg(const char *sig)
{
    if (*sig != 'F') return sig + 1;
    if (sig[1] != '{') abort();
    const char *end = strchr(sig + 2, '}');
    if (!end) abort();
    return end + 1;
}

static bool floating(char type) { return type == 'f' || type == 'd'; }

uint64_t shuttle_intel_call(void *host, const char *sig, const uint64_t *slots, uint64_t fp_result[2])
{
    struct registers regs = {0};
    uint64_t stack[MAX_ARGS];
    size_t gp = 0, fp = 0, spilled = 0;
    for (const char *p = sig + 1; *p; p = next_arg(p), ++slots) {
        if (floating(*p) && fp < 8) regs.floating[fp++] = *slots;
        else if (!floating(*p) && gp < 6) regs.integer[gp++] = *slots;
        else {
            if (spilled == MAX_ARGS) abort();
            stack[spilled++] = *slots;
        }
    }
    return shuttle_intel_invoke(host, &regs, stack, spilled, fp_result);
}

/* The executable entries live in the signed text segment. A published entry
   keeps its original guest address and signature for the process lifetime. */
static pthread_mutex_t callback_lock = PTHREAD_MUTEX_INITIALIZER;
static struct { uint64_t guest; char *sig; } callbacks[MAX_CALLBACKS];
static size_t callback_count;

void *tl_x64_host_fn(uint64_t guest, const char *sig)
{
    uintptr_t base = (uintptr_t)shuttle_intel_callbacks;
    if (!guest || !sig || guest - base < MAX_CALLBACKS * CALLBACK_STRIDE) return NULL;
    pthread_mutex_lock(&callback_lock);
    size_t index = 0;
    while (index < callback_count &&
           (callbacks[index].guest != guest || strcmp(callbacks[index].sig, sig))) ++index;
    if (index == callback_count && index < MAX_CALLBACKS) {
        char *copy = strdup(sig);
        if (copy) {
            callbacks[index].sig = copy;
            callbacks[index].guest = guest;
            ++callback_count;
        }
    }
    void *result = index < callback_count ? (void *)(base + index * CALLBACK_STRIDE) : NULL;
    pthread_mutex_unlock(&callback_lock);
    return result;
}

uint64_t SHUTTLE_SYSV shuttle_intel_dispatch(size_t index, const struct registers *regs, const uint64_t *stack)
{
    const char *sig = callbacks[index].sig;
    uint64_t slots[MAX_ARGS];
    size_t gp = 0, fp = 0, count = 0;
    for (const char *p = sig + 1; *p; p = next_arg(p)) {
        if (count == MAX_ARGS) abort();
        if (floating(*p) && fp < 8) slots[count++] = regs->floating[fp++];
        else if (!floating(*p) && gp < 6) slots[count++] = regs->integer[gp++];
        else slots[count++] = *stack++;
    }
    return tl_guest_callv(callbacks[index].guest, sig, slots);
}
