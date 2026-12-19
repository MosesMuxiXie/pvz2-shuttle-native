/* SPDX-License-Identifier: GPL-2.0-or-later
 * Native launchers export only machine-generated diagnostic fields. Never
 * include guest messages, request URLs, arbitrary detail strings or saves. */
#ifndef SHUTTLE_DIAGNOSTIC_SUMMARY_H
#define SHUTTLE_DIAGNOSTIC_SUMMARY_H
#include <stdio.h>
#include <string.h>

static int shuttle_summary_field(const char *start, size_t size)
{
    static const char *const keys[] = {
        "stage", "status", "event", "result", "duration_ms", "elapsed_ms",
        "architecture", "os_version", "build", "processors", "physical_memory_mib",
        "available_memory_mib", "system_available_mib", "process_peak_working_set_mib",
        "process_working_set_mib", "process_private_mib", "process_peak_rss_mib",
        "disk_install_available_mib", "disk_temp_available_mib", "free_mib", "total_mib",
        "page_size", "display_surface", "fps_limit", "high_resolution",
        "apk_present", "obb_present", "egl_present", "gles_present", "functions",
        "sse2", "ssse3", "sse4_1", "sse4_2", "avx", "avx2", "cx16",
        "mode", "changed_slots", "lookups", "first_failure", "callbacks",
        "returns", "profile_entries", "coverage", "stubs", "helpers",
        "received_bytes", "total_bytes", "rate_bytes_per_second", "win32_error",
        "rss_mib", "peak_mib", "available_mib", "heap_mib", "allocation_failures",
        "textures", "texture_mib", "uploads", "frames", "fps", "frame_ms",
        "low_memory", "decode_budget_mib", "aot_loaded", "monitor_exit", "http", "bytes",
        "largest_texture_mib", "same_size_reuploads"
    };
    size_t split = strcspn(start, "=:");
    if (split >= size || size - split < 2 || size - split > 48) return 0;
    for (size_t i = 0; i < sizeof(keys) / sizeof(keys[0]); ++i) {
        if (strlen(keys[i]) != split || memcmp(start, keys[i], split)) continue;
        const char *allowed = i < 4 || !strcmp(keys[i], "mode") || !strcmp(keys[i], "architecture")
            ? "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-"
            : "0123456789.x/-";
        return strspn(start + split + 1, allowed) == size - split - 1;
    }
    return 0;
}

static int shuttle_summary_write(FILE *input, FILE *output)
{
    char line[4096];
    unsigned rows = 0;
    int skip = 0;
    while (rows < 2048 && fgets(line, sizeof line, input)) {
        int continuation = !strchr(line, '\n') && !feof(input);
        int ignore = skip || continuation;
        skip = continuation;
        if (ignore) continue;
        const char *p = line;
        if (*p == '[') {
            const char *end = strchr(p, ']');
            if (!end) continue;
            p = end + 1;
            p += strspn(p, " \t");
        }
        if (!strncmp(p, "shuttle: ", 9)) p += 9;
        if (!strncmp(p, "x64: ", 5)) p += 5;
        static const char *const codes[] = {
            "AOT-001", "AOT-002", "AOT-003", "CORE-001", "CORE-040", "CORE-254",
            "INPUT-001", "INPUT-002", "MEM-001", "MEM-002", "DISK-001", "NET-001",
            "GPU-001", "GPU-002", "CPU-001", "CPU-002", "SYS-001", "SYS-002",
            "NET-002", "LOG-001", "undefined instruction", "SHUTTLE fatal"
        };
        for (size_t k = 0; k < sizeof(codes) / sizeof(codes[0]); ++k) {
            if (strstr(p, codes[k])) {
                if (fprintf(output, "error=%s\n", codes[k]) < 0) return -1;
                ++rows;
                break;
            }
        }
        size_t stamp = strspn(p, "0123456789");
        if (stamp && !strncmp(p + stamp, " pid=", 5)) {
            p += stamp + 5;
            p += strspn(p, "0123456789");
        } else if (strncmp(p, "stage=", 6) && strncmp(p, "environment=", 12) &&
            strncmp(p, "telemetry=runtime ", 18) && strncmp(p, "AOT ", 4) &&
            strncmp(p, "time=", 5) && strncmp(p, "event=", 6)) continue;
        if (!strncmp(p, "environment=", 12)) p += 12;
        int printed = 0;
        while (*p) {
            p += strspn(p, " \t\r\n");
            size_t size = strcspn(p, " \t\r\n");
            if (!size) break;
            if (shuttle_summary_field(p, size)) {
                if (fprintf(output, "%s%.*s", printed ? " " : "", (int)size, p) < 0) return -1;
                printed = 1;
            }
            p += size;
        }
        if (printed) {
            if (fputc('\n', output) == EOF) return -1;
            ++rows;
        }
    }
    return ferror(input) ? -1 : (int)rows;
}
#endif
