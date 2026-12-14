/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef SHUTTLE_CRASH_REPORT_H
#define SHUTTLE_CRASH_REPORT_H

#include <signal.h>
#include <stdint.h>

void shuttle_crash_report_values(int fd, int signal_number, int signal_code,
                                 uintptr_t fault_address, uintptr_t pc, uintptr_t sp, uintptr_t fp);
int shuttle_crash_install(void);

#endif
