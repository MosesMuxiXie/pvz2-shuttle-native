/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "crash-report.h"

#include <sys/wait.h>
#include <sys/resource.h>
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

    /* Test delivery and default termination in a disposable process. */
    if (pipe(descriptors)) return 3;
    pid_t child = fork();
    if (child < 0) return 4;
    if (!child) {
        struct rlimit limit = {0, 0};
        setrlimit(RLIMIT_CORE, &limit);
        close(descriptors[0]);
        if (dup2(descriptors[1], STDERR_FILENO) < 0 || shuttle_crash_install() != 4) _exit(5);
        close(descriptors[1]);
        alarm(5);
        raise(SIGSEGV);
        raise(SIGSEGV);
        _exit(6);
    }
    close(descriptors[1]);
    int status = 0;
    if (waitpid(child, &status, 0) != child || !WIFSIGNALED(status) || WTERMSIG(status) != SIGSEGV) {
        fprintf(stderr, "unexpected crash test status %d\n", status);
        return 7;
    }
    count = read(descriptors[0], output, sizeof(output) - 1);
    close(descriptors[0]);
    if (count <= 0) return 8;
    output[count] = 0;
    require_contains(output, "CRASH: signal=SIGSEGV");
    require_contains(output, "host_pc=0x");
    if (strstr(output + 1, "CRASH: signal=")) return 9;
    puts("macOS crash diagnostics: signal, fault address, host context and default termination verified");
    return 0;
}
