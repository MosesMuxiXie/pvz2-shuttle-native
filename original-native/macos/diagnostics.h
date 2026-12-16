/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef SHUTTLE_MAC_DIAGNOSTICS_H
#define SHUTTLE_MAC_DIAGNOSTICS_H

#include <stdint.h>

uint64_t shuttle_diagnostic_stage_begin(const char *name);
void shuttle_diagnostic_stage_end(const char *name, uint64_t started, const char *status, const char *detail);
void shuttle_diagnostic_event(const char *name, const char *status, const char *detail);
void shuttle_diagnostic_telemetry(void);

#endif
