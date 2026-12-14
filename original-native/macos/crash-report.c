/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "crash-report.h"

#include <stddef.h>
#include <sys/ucontext.h>
#include <unistd.h>

#if defined(__x86_64__)
void tl_x64_crash_note_fd(int fd, uint64_t host_pc);
#endif

typedef struct {
    char bytes[384];
    size_t used;
} crash_line;

static void append_char(crash_line *line, char value)
{
    if (line->used < sizeof(line->bytes)) line->bytes[line->used++] = value;
}

static void append_text(crash_line *line, const char *text)
{
    if (!text) return;
    while (*text && line->used < sizeof(line->bytes)) append_char(line, *text++);
}

static void append_uint(crash_line *line, uint64_t value)
{
    char digits[20];
    size_t count = 0;
    do {
        digits[count++] = (char)('0' + value % 10);
        value /= 10;
    } while (value && count < sizeof(digits));
    while (count) append_char(line, digits[--count]);
}

static void append_hex(crash_line *line, uintptr_t value)
{
    static const char digits[] = "0123456789abcdef";
    char reversed[2 * sizeof(value)];
    size_t count = 0;
    append_text(line, "0x");
    do {
        reversed[count++] = digits[value & 15];
        value >>= 4;
    } while (value && count < sizeof(reversed));
    while (count) append_char(line, reversed[--count]);
}

static const char *signal_name(int signal_number)
{
    switch (signal_number) {
    case SIGSEGV: return "SIGSEGV";
    case SIGBUS: return "SIGBUS";
    case SIGILL: return "SIGILL";
    case SIGFPE: return "SIGFPE";
    default: return "UNKNOWN";
    }
}

static void write_line(int fd, const char *bytes, size_t length)
{
    while (length) {
        ssize_t written = write(fd, bytes, length);
        if (written <= 0) return;
        bytes += (size_t)written;
        length -= (size_t)written;
    }
}

void shuttle_crash_report_values(int fd, int signal_number, int signal_code,
                                 uintptr_t fault_address, uintptr_t pc, uintptr_t sp, uintptr_t fp)
{
    crash_line line = {0};
    append_text(&line, "CRASH: signal=");
    append_text(&line, signal_name(signal_number));
    append_text(&line, " number=");
    append_uint(&line, (uint64_t)(unsigned)signal_number);
    append_text(&line, " code=");
    if (signal_code < 0) {
        append_char(&line, '-');
        append_uint(&line, (uint64_t)(-(int64_t)signal_code));
    } else {
        append_uint(&line, (uint64_t)(unsigned)signal_code);
    }
    append_text(&line, " address=");
    append_hex(&line, fault_address);
    append_text(&line, " host_pc=");
    append_hex(&line, pc);
    append_text(&line, " host_sp=");
    append_hex(&line, sp);
    append_text(&line, " host_fp=");
    append_hex(&line, fp);
    append_char(&line, '\n');
    write_line(fd, line.bytes, line.used);
}

static void fatal_signal(int signal_number, siginfo_t *info, void *raw_context)
{
    uintptr_t pc = 0, sp = 0, fp = 0;
    ucontext_t *context = raw_context;
    if (context && context->uc_mcontext) {
#if defined(__x86_64__)
        pc = (uintptr_t)context->uc_mcontext->__ss.__rip;
        sp = (uintptr_t)context->uc_mcontext->__ss.__rsp;
        fp = (uintptr_t)context->uc_mcontext->__ss.__rbp;
#elif defined(__aarch64__)
        pc = (uintptr_t)context->uc_mcontext->__ss.__pc;
        sp = (uintptr_t)context->uc_mcontext->__ss.__sp;
        fp = (uintptr_t)context->uc_mcontext->__ss.__fp;
#endif
    }
    shuttle_crash_report_values(STDERR_FILENO, signal_number, info ? info->si_code : 0,
                                (uintptr_t)(info ? info->si_addr : NULL), pc, sp, fp);
#if defined(__x86_64__)
    tl_x64_crash_note_fd(STDERR_FILENO, (uint64_t)pc);
#endif
    /* Do not rely on Darwin exposing SA_RESETHAND on a subsequent query.
       A synchronous fault retries its instruction with the original context. */
    signal(signal_number, SIG_DFL);
    if (!info || info->si_code <= 0) raise(signal_number);
}

int shuttle_crash_install(void)
{
    static const int signals[] = {SIGSEGV, SIGBUS, SIGILL, SIGFPE};
    struct sigaction action = {0};
    sigemptyset(&action.sa_mask);
    action.sa_sigaction = fatal_signal;
    action.sa_flags = SA_SIGINFO | SA_RESETHAND | SA_NODEFER;
    int installed = 0;
    for (size_t i = 0; i < sizeof(signals) / sizeof(signals[0]); ++i)
        if (sigaction(signals[i], &action, NULL) == 0) ++installed;
    return installed;
}
