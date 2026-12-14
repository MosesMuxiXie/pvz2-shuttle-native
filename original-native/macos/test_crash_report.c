/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "crash-report.h"

#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#if defined(__x86_64__)
void tl_x64_crash_note_fd(int fd, uint64_t pc) { (void)fd; (void)pc; }
#endif

static void require_contains(const char *text, const char *needle)
{
    if (!strstr(text, needle)) {
        fprintf(stderr, "Missing crash diagnostic field: %s\n%s", needle, text);
        exit(1);
    }
}

int main(void)
{
    int descriptors[2];
    if (pipe(descriptors) != 0) return 1;
    shuttle_crash_report_values(descriptors[1], SIGSEGV, 1, 0, 0x17ef4e8b1u, 0x7000, 0x7100);
    close(descriptors[1]);

    char output[512];
    ssize_t count = read(descriptors[0], output, sizeof(output) - 1);
    close(descriptors[0]);
    if (count <= 0) return 2;
    output[count] = 0;
    require_contains(output, "signal=SIGSEGV");
    require_contains(output, "code=1");
    require_contains(output, "address=0x0");
    require_contains(output, "host_pc=0x17ef4e8b1");
    require_contains(output, "host_sp=0x7000");
    require_contains(output, "host_fp=0x7100");

    if (shuttle_crash_install() != 4) return 3;
    struct sigaction installed = {0};
    if (sigaction(SIGSEGV, NULL, &installed) != 0 ||
        !(installed.sa_flags & SA_SIGINFO) || !(installed.sa_flags & SA_RESETHAND)) return 4;
    puts("macOS crash diagnostics: signal, fault address, host context and handlers verified");
    return 0;
}
