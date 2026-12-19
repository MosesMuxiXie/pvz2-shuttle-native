/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "shuttle-session.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <stdatomic.h>
#ifdef _WIN32
#include <windows.h>
#include <bcrypt.h>
#include <psapi.h>
#include <wchar.h>
#include <tlhelp32.h>
#define PATH_CHAR wchar_t
static SRWLOCK lock = SRWLOCK_INIT;
#define LOCK() AcquireSRWLockExclusive(&lock)
#define UNLOCK() ReleaseSRWLockExclusive(&lock)
#define OPEN _wfopen
#define READ L"rb"
#define WRITE L"wb"
#define APPEND L"ab"
#define REPLACE(a,b) MoveFileExW(a,b,MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH)
#else
#include <unistd.h>
#include <strings.h>
#include <pthread.h>
#include <spawn.h>
#include <mach/mach.h>
#include <mach-o/dyld.h>
#include <sys/event.h>
#include <sys/resource.h>
#include <CommonCrypto/CommonDigest.h>
#define PATH_CHAR char
static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
#define LOCK() pthread_mutex_lock(&lock)
#define UNLOCK() pthread_mutex_unlock(&lock)
#define OPEN fopen
#define READ "rb"
#define WRITE "wb"
#define APPEND "ab"
#define REPLACE(a,b) rename(a,b)
#endif

static PATH_CHAR folder[2048];
static atomic_int running;
static unsigned long pid;
static atomic_uint_fast64_t frames, textures, uploads, tex_bytes, failures, largest_upload, reuploads;
static atomic_uint level_id;
static atomic_int_fast64_t heap;
static _Atomic(const char *) scene = "startup", event = "start", fault;
static uint64_t last_ms, last_frames;
static atomic_int low, pressure, aot_loaded;
static char sample[900];
static unsigned long long now_ms(void)
{
#ifdef _WIN32
    return GetTickCount64();
#else
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (unsigned long long)t.tv_sec * 1000 + t.tv_nsec / 1000000;
#endif
}

static void path_for(PATH_CHAR *out, const char *name)
{
#ifdef _WIN32
    swprintf(out, 2200, L"%ls\\shuttle-%hs", folder, name);
#else
    snprintf(out, 2200, "%s/shuttle-%s", folder, name);
#endif
}

/* Caller holds lock. Only constant strings and numeric measurements enter
 * the ring. Rolling over keeps the last two MiB per stream. */
static void append(const char *name, const char *detail)
{
    PATH_CHAR path[2200], old[2200];
    path_for(path, name);
    FILE *f = OPEN(path, APPEND);
    if (!f) return;
    if (!fseek(f, 0, SEEK_END) && ftell(f) >= 1024 * 1024) {
        fclose(f);
        char other[64];
        snprintf(other, sizeof other, "%s.previous", name);
        path_for(old, other);
        REPLACE(path, old);
        f = OPEN(path, WRITE);
        if (!f) return;
    }
    fprintf(f, "%lld pid=%lu %s\n", (long long)time(NULL), pid, detail);
    fclose(f);
}

static void update(const char *state, const char *reason)
{
    PATH_CHAR path[2200], tmp[2200];
    path_for(path, "last-session.json");
    path_for(tmp, "last-session.tmp");
    FILE *f = OPEN(tmp, WRITE);
    if (!f) return;
    int ok = fprintf(f, "{\"version\":\"26.11.1-t3\",\"pid\":%lu,\"state\":\"%s\",\"reason\":\"%s\","
                        "\"time\":%lld,\"snapshot\":\"%s\"}\n",
                     pid, state, reason, (long long)time(NULL), sample) > 0;
    if (fclose(f) || !ok) return;
#ifdef _WIN32
    /* A concurrent reader of last-session.json may deny delete-sharing.
     * Bound the wait even when the log directory is permanently locked. */
    for (unsigned n = 0; n < 5; ++n) {
        if (REPLACE(tmp, path)) return;
        DWORD error = GetLastError();
        if (error != ERROR_ACCESS_DENIED && error != ERROR_SHARING_VIOLATION) return;
        Sleep(10u << n);
    }
#endif
    REPLACE(tmp, path);
}

static int unfinished(unsigned long expected)
{
    PATH_CHAR path[2200];
    path_for(path, "last-session.json");
    FILE *f = OPEN(path, READ);
    if (!f) return 0;
    char data[1600] = {0}, key[64];
    size_t n = fread(data, 1, sizeof data - 1, f);
    fclose(f);
    snprintf(key, sizeof key, "\"pid\":%lu,", expected);
    if (!n || !strstr(data, "\"state\":\"running\"") || (expected && !strstr(data, key))) return 0;
    const char *start = strstr(data, "\"snapshot\":\"");
    if (start) {
        start += strlen("\"snapshot\":\"");
        size_t len = strcspn(start, "\"");
        if (len < sizeof sample && strspn(start, "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789 =._-") >= len) {
            memcpy(sample, start, len);
            sample[len] = 0;
        }
    }
    return 1;
}

static void observe_exit(unsigned long code)
{
    if (!unfinished(pid)) return;
    const char *reason = strstr(sample, "fault=AOT-003") ? "AOT-003" :
                         code == 0xc000001d ? "CPU-001" :
                         code == 0xc0000005 ? "CPU-002" :
                         code == 0xc0000017 ? "MEM-002" : "SYS-002";
    /* Correlate only fixed crash markers, never import register dumps, file
     * names, arbitrary exception descriptions or player data. */
    PATH_CHAR log[2200];
    path_for(log, "startup.log");
    FILE *input = OPEN(log, READ);
    if (input) {
        char line[1024];
        if (fseek(input, -65536L, SEEK_END)) rewind(input);
        while (fgets(line, sizeof line, input)) {
            if (strstr(line, "AOT-003: unit pc=")) { reason = "AOT-003"; break; }
            if (strstr(line, "CRASH: signal=SIGILL")) reason = "CPU-001";
            if (strstr(line, "CRASH: signal=SIGBUS") || strstr(line, "CRASH: signal=SIGSEGV")) reason = "CPU-002";
        }
        fclose(input);
    }
    char text[1100];
    snprintf(text, sizeof text, "%s monitor_exit=%lu %s", reason, code, sample);
    append("crash.log", text);
    if (unfinished(pid)) update("abnormal", reason);
}

int shuttle_watch(const char *value)
{
    if (!value || !*value || value[strspn(value, "0123456789")]) return 2;
    pid = strtoul(value, NULL, 10);
    if (!pid || pid > 0x7fffffff) return 2;
#ifdef _WIN32
    DWORD length = GetEnvironmentVariableW(L"SHUTTLE_LOG_DIR", folder, 2048);
    if (!length || length >= 2048) return 2;
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    PROCESSENTRY32W pe = {.dwSize = sizeof pe};
    DWORD parent = 0;
    if (snap == INVALID_HANDLE_VALUE) return 2;
    if (Process32FirstW(snap, &pe)) do {
        if (pe.th32ProcessID == GetCurrentProcessId()) { parent = pe.th32ParentProcessID; break; }
    } while (Process32NextW(snap, &pe));
    CloseHandle(snap);
    if (parent != pid) return 2;
    HANDLE process = OpenProcess(SYNCHRONIZE | PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (!process) return 2;
    DWORD code = 0;
    WaitForSingleObject(process, INFINITE);
    GetExitCodeProcess(process, &code);
    CloseHandle(process);
    observe_exit(code);
#else
    const char *dir = getenv("SHUTTLE_LOG_DIR");
    if (!dir || strlen(dir) >= sizeof folder || getppid() != (pid_t)pid) return 2;
    snprintf(folder, sizeof folder, "%s", dir);
    struct kevent ev;
    int kq = kqueue();
    if (kq < 0) return 2;
    EV_SET(&ev, pid, EVFILT_PROC, EV_ADD | EV_ONESHOT, NOTE_EXIT, 0, NULL);
    if (kevent(kq, &ev, 1, &ev, 1, NULL) == 1) observe_exit(0);
    close(kq);
#endif
    return 0;
}

static void monitor(void)
{
#ifdef _WIN32
    wchar_t exe[32768], cmd[32768];
    DWORD n = GetModuleFileNameW(NULL, exe, 32768);
    if (!n || n > 32700) return;
    swprintf(cmd, 32768, L"\"%ls\" --watch-session %lu", exe, pid);
    STARTUPINFOW si = {.cb = sizeof si};
    PROCESS_INFORMATION pi;
    wchar_t cwd[MAX_PATH];
    DWORD len = GetSystemDirectoryW(cwd, MAX_PATH);
    if (len && len < MAX_PATH && CreateProcessW(exe, cmd, NULL, NULL, FALSE, CREATE_NO_WINDOW, NULL, cwd, &si, &pi)) {
        CloseHandle(pi.hThread);
        CloseHandle(pi.hProcess);
    }
#else
    extern char **environ;
    char exe[4096], number[32];
    uint32_t size = sizeof exe;
    if (_NSGetExecutablePath(exe, &size)) return;
    snprintf(number, sizeof number, "%lu", pid);
    char *argv[] = {exe, "--watch-session", number, NULL};
    pid_t child;
    posix_spawnattr_t attr;
    posix_spawnattr_init(&attr);
    posix_spawnattr_setflags(&attr, POSIX_SPAWN_CLOEXEC_DEFAULT);
    posix_spawn(&child, exe, NULL, &attr, argv, environ);
    posix_spawnattr_destroy(&attr);
#endif
}

void shuttle_memory_profile(int enabled) { low = enabled != 0; }

size_t shuttle_texture_budget(void)
{
    return (low || pressure ? 2u : 16u) << 20;
}

void shuttle_allocated(int64_t delta, int failed)
{
    atomic_fetch_add_explicit(&heap, delta, memory_order_relaxed);
    if (failed) { ++failures; event = "MEM-002"; }
}
void shuttle_frame(int success)
{
    if (success) ++frames;
    else { fault = "GPU-002"; event = "swap-failed"; }
}

/* One GL upload context. Track GPU storage estimates by name, never hold
 * guest-owned pixel pointers or evict a texture the game still uses. */
void shuttle_texture(unsigned id, uint64_t bytes)
{
    static atomic_uint_fast64_t sizes[65536];
    if (!id || id >= 65536) return;
    uint64_t prev = atomic_exchange(&sizes[id], bytes);
    if (bytes) {
        ++uploads;
        if (bytes == prev) ++reuploads;
        if (bytes > largest_upload) largest_upload = bytes;
        event = "texture-upload";
    }
    if (prev && !bytes) { --textures; event = "texture-free"; }
    if (!prev && bytes) ++textures;
    atomic_fetch_add(&tex_bytes, bytes - prev);
}

static void snapshot(void)
{
    uint64_t rss = 0, peak = 0, avail = 0;
#ifdef _WIN32
    PROCESS_MEMORY_COUNTERS pm = {.cb = sizeof pm};
    MEMORYSTATUSEX mem = {.dwLength = sizeof mem};
    if (GetProcessMemoryInfo(GetCurrentProcess(), &pm, sizeof pm)) {
        rss = pm.WorkingSetSize;
        peak = pm.PeakWorkingSetSize;
    }
    if (GlobalMemoryStatusEx(&mem)) avail = mem.ullAvailPhys;
#else
    struct mach_task_basic_info info;
    mach_msg_type_number_t size = MACH_TASK_BASIC_INFO_COUNT;
    if (task_info(mach_task_self(), MACH_TASK_BASIC_INFO, (task_info_t)&info, &size) == KERN_SUCCESS)
        rss = info.resident_size;
    struct rusage usage;
    if (!getrusage(RUSAGE_SELF, &usage)) peak = usage.ru_maxrss;
    vm_statistics64_data_t vm;
    size = HOST_VM_INFO64_COUNT;
    mach_port_t host = mach_host_self();
    if (host_statistics64(host, HOST_VM_INFO64, (host_info64_t)&vm, &size) == KERN_SUCCESS)
        avail = ((uint64_t)vm.free_count + vm.inactive_count) * vm_page_size;
    mach_port_deallocate(mach_task_self(), host);
#endif
    uint64_t ms = now_ms(), count = frames, dt = ms - last_ms, df = count - last_frames;
    last_ms = ms;
    last_frames = count;
    pressure = avail && avail < (768ull << 20);
    const char *reason = fault;
#ifdef _WIN32
    long long heap_mib = atomic_load(&heap) >> 20;
#else
    long long heap_mib = -1;
#endif
    snprintf(sample, sizeof sample, "rss_mib=%llu peak_mib=%llu available_mib=%llu pressure=%s heap_mib=%lld "
             "allocation_failures=%llu textures=%llu texture_mib=%llu uploads=%llu frames=%llu fps=%.1f "
             "frame_ms=%.2f scene=%s last=%s low_memory=%d decode_budget_mib=%u aot_loaded=%d fault=%s "
             "largest_texture_mib=%llu same_size_reuploads=%llu level_asset=%08x",
             (unsigned long long)(rss >> 20), (unsigned long long)(peak >> 20), (unsigned long long)(avail >> 20),
             pressure ? "MEM-001" : avail ? "normal" : "unknown", heap_mib, (unsigned long long)failures,
             (unsigned long long)textures, (unsigned long long)(tex_bytes >> 20), (unsigned long long)uploads,
             (unsigned long long)count, dt ? df * 1000.0 / dt : 0, df ? (double)dt / df : 0,
             atomic_load(&scene), atomic_load(&event), atomic_load(&low),
             (unsigned)(shuttle_texture_budget() >> 20), atomic_load(&aot_loaded), reason ? reason : "none",
             (unsigned long long)(largest_upload >> 20), (unsigned long long)reuploads, atomic_load(&level_id));
    append("memory.log", sample);
    if (running) update("running", reason ?: "pending");
}

#ifdef _WIN32
static DWORD WINAPI sampler(void *unused)
#else
static void *sampler(void *unused)
#endif
{
    (void)unused;
    while (running) {
#ifdef _WIN32
        Sleep(pressure ? 1000 : 5000);
#else
        sleep(pressure ? 1 : 5);
#endif
        LOCK();
        if (running) snapshot();
        UNLOCK();
    }
    return 0;
}

void shuttle_session_start(const char *dir)
{
#ifdef _WIN32
    (void)dir;
    pid = GetCurrentProcessId();
    DWORD len = GetEnvironmentVariableW(L"SHUTTLE_LOG_DIR", folder, 2048);
    if (!len) len = GetCurrentDirectoryW(2048, folder);
    if (!len || len >= 2048) return;
    SetEnvironmentVariableW(L"SHUTTLE_LOG_DIR", folder);
#else
    pid = getpid();
    if (!dir || strlen(dir) >= sizeof folder) return;
    strcpy(folder, dir);
    setenv("SHUTTLE_LOG_DIR", dir, 1);
#endif
    low = getenv("SHUTTLE_LOW_MEMORY") && !strcmp(getenv("SHUTTLE_LOW_MEMORY"), "1");
    if (unfinished(0)) {
        append("crash.log", "SYS-002 unfinished previous session");
        append("crash.log", sample);
    }
    last_ms = now_ms();
    running = 1;
    append("runtime.log", "start version=26.11.1-t3");
    snapshot();
    monitor();
#ifdef _WIN32
    HANDLE th = CreateThread(NULL, 0, sampler, NULL, 0, NULL);
    if (th) CloseHandle(th);
#else
    pthread_t th;
    if (!pthread_create(&th, NULL, sampler, NULL)) pthread_detach(th);
#endif
}

void shuttle_session_end(int failed)
{
    LOCK();
    if (running) {
        running = 0;
        snapshot();
        const char *reason = fault;
        if (failed && !reason) reason = "SYS-002";
        if (reason) append("crash.log", sample);
        append("runtime.log", reason ?: "normal-exit");
        update(reason ? "abnormal" : "ended", reason ?: "normal");
    }
    UNLOCK();
}

int shuttle_diagnostic_line(const char *line)
{
    const char *marker = NULL;
    const char *level = strstr(line, "packages/levels/");
    if (strstr(line, "AOT-003")) { marker = "AOT-003"; fault = marker; }
    else if (strstr(line, "AOT indirect mode=cache-only")) { marker = "aot-verified"; aot_loaded = 1; }
    else if (strstr(line, "first frame presented")) { marker = "first-frame"; scene = "game"; }
    else if (strstr(line, "marketdialog.")) { marker = "market-assets"; scene = "market"; }
    else if (strstr(line, "seedchooser")) { marker = "seed-chooser"; scene = "selection"; }
    else if (strstr(line, "worldmap")) { marker = "map-assets"; scene = "map"; }
    else if (level || strstr(line, "levelintro") || strstr(line, "lawnmower") || strstr(line, "Zomboss_")) {
        if (level) {
            level += strlen("packages/levels/");
            size_t n = strspn(level, "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-");
            if (n && n <= 80 && (!strncmp(level+n, ".rton", 5) || !strncmp(level+n, ".json", 5))) {
                uint32_t key = 2166136261u;
                for (size_t k = 0; k < n; ++k) key = (key ^ (unsigned char)level[k]) * 16777619u;
                level_id = key;
            }
        }
        marker = "battle-assets";
        scene = "battle";
    }
    else if (strstr(line, "GPU-001")) marker = "GPU-001";
    else if (strstr(line, "undefined instruction") && !fault) { marker = "CPU-001"; fault = marker; }
    if (marker && running && event != marker) {
        event = marker;
        LOCK();
        append("runtime.log", marker);
        if (fault) { append("crash.log", marker); snapshot(); }
        UNLOCK();
    }
    /* The guest logs arbitrary HTTP parameters and serialized player data.
     * Keep only fixed lifecycle markers from its Android logger. */
    if ((strstr(line, "android[") || strstr(line, "/PvZ2Debug") || strstr(line, "persistence ")) &&
        !strstr(line, "AGE_GATE_SHOWN") && !strstr(line, "NOTICE_SHOWN") &&
        !strstr(line, "its save is loaded")) return 0;
    if (strstr(line, "ConfigWrite") || strstr(line, "ConfigRead") || strstr(line, "CDN cache write failed:") ||
        strstr(line, "CDN cache staged bundled copy") || strstr(line, "CDN cache kept local copy")) return 0;
    return !strstr(line, "://") && !strstr(line, "Bearer ") && !strstr(line, "Authorization") &&
           !strstr(line, "playerId") && !strstr(line, "accountId") && !strstr(line, "token=");
}

void shuttle_network(uint64_t token, const char *resource, const char *status, const char *type,
                     const unsigned char *body, size_t length, int code)
{
    if (!running) return;
    unsigned char hash[32] = {0};
    char hex[65] = "-", text[384];
    if (body && length) {
#ifdef _WIN32
        int ok = BCryptHash(BCRYPT_SHA256_ALG_HANDLE, NULL, 0, (PUCHAR)body, (ULONG)length, hash, sizeof hash) == 0;
#else
        int ok = CC_SHA256(body, (CC_LONG)length, hash) != NULL;
#endif
        if (ok) for (unsigned i = 0; i < 32; ++i) snprintf(hex + 2*i, 3, "%02x", hash[i]);
    }
    const char *mime = !type ? "unknown" : !strncmp(type, "text/html", 9) ? "html" :
        strstr(type, "json") ? "json" : strstr(type, "gzip") ? "gzip" : strstr(type, "tar") ? "tar" : "other";
    snprintf(text, sizeof text, "id=%llu host=%s path=/%s status=%s http=%d type=%s bytes=%zu sha256=%s",
             (unsigned long long)token, resource ? "www.pvz2shuttle.cn" : "other",
             resource ?: "other", status, code, mime, length, hex);
    LOCK();
    append("network.log", text);
    UNLOCK();
}
