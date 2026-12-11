/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef SHUTTLE_INTEL_CALLS_H
#define SHUTTLE_INTEL_CALLS_H

#include <stdint.h>

/* Also exercise the Darwin x86-64 convention with Clang on the Windows host. */
#define SHUTTLE_SYSV __attribute__((sysv_abi))

uint64_t shuttle_intel_call(void *host, const char *sig, const uint64_t *slots, uint64_t fp_result[2]);
void *tl_x64_host_fn(uint64_t guest, const char *sig);

#endif
