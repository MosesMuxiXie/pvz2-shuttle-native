/* SPDX-License-Identifier: GPL-2.0-or-later
 * Development host for the SHUTTLE JNI and display bring-up.
 */
#include <windows.h>
#include <windowsx.h>
#include <objbase.h>
#include <shellapi.h>
#include <psapi.h>
#include <winreg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "consent-host.h"
#include "shuttle-session.h"
#include "battle-keys.h"
#include "windows-icon.h"
#include "husk-tl-pvz2.h"
#include "husk-tl-jni.h"
#include "husk-tl-xmem.h"
#if defined(__x86_64__)
#include "husk-tl-x64.h"
#endif

void tl_win_install_crash_handler(void);
void tl_audio_install(void);
const char *shuttle_startup_error(void);
#if defined(__x86_64__)
int shuttle_guest_failed(void);
int shuttle_host_digest(char hex[65]);
unsigned shuttle_verify_aot(const char *dir, const char *apk);
#endif

static tl_ga_config config;
static HWND window;
static int ready;
static int touch_down;
static WPARAM touch_key;
static int app_active = 1;
static int window_minimized;
static int guest_in_background;
static WCHAR pending_high_surrogate;
static float last_touch_x;
static float last_touch_y;
static HANDLE game_worker;
static int close_pending;
static int worker_done;
static int first_frame_logged;
static WCHAR loading[160] = L"PvZ 2 SHUTTLE  ·  正在启动游戏…";
static ULONGLONG session_started;

static ULONGLONG stage_begin(const char *name)
{
    ULONGLONG started = GetTickCount64();
    fprintf(stderr, "stage=%s status=begin elapsed_ms=%llu\n", name,
            (unsigned long long)(started - session_started));
    fflush(stderr);
    return started;
}

static void stage_end(const char *name, ULONGLONG started, const char *status, const char *detail)
{
    fprintf(stderr, "stage=%s status=%s duration_ms=%llu elapsed_ms=%llu",
            name, status, (unsigned long long)(GetTickCount64() - started),
            (unsigned long long)(GetTickCount64() - session_started));
    if (detail && *detail) fprintf(stderr, " detail=%s", detail);
    fputc('\n', stderr);
    fflush(stderr);
}

static void log_device_name(const WCHAR *value)
{
    char text[256];
    int count = WideCharToMultiByte(CP_UTF8, 0, value, -1, text, sizeof(text), NULL, NULL);
    if (count <= 0) return;
    for (int i = 0; i < count; ++i)
        if (text[i] == '\r' || text[i] == '\n' || text[i] == '\t') text[i] = ' ';
    fprintf(stderr, "environment=display_adapter:%s\n", text);
}

static void log_processor_name(void)
{
    HKEY key = NULL;
    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE,
        L"HARDWARE\\DESCRIPTION\\System\\CentralProcessor\\0", 0, KEY_QUERY_VALUE, &key) != ERROR_SUCCESS)
        return;
    WCHAR name[256] = {0};
    DWORD type = 0, bytes = sizeof(name);
    LONG result = RegQueryValueExW(key, L"ProcessorNameString", NULL, &type, (BYTE *)name, &bytes);
    RegCloseKey(key);
    if (result == ERROR_SUCCESS && type == REG_SZ) {
        char text[512];
        int count = WideCharToMultiByte(CP_UTF8, 0, name, -1, text, sizeof(text), NULL, NULL);
        if (count > 0) fprintf(stderr, "environment=cpu_model:%s\n", text);
    }
}

static void log_environment(const char *architecture)
{
    SYSTEM_INFO system = {0};
    MEMORYSTATUSEX memory = {.dwLength = sizeof(memory)};
    GetNativeSystemInfo(&system);
    const BOOL memory_ok = GlobalMemoryStatusEx(&memory);
    OSVERSIONINFOW version = {.dwOSVersionInfoSize = sizeof(version)};
    HMODULE ntdll = GetModuleHandleW(L"ntdll.dll");
    typedef LONG (WINAPI *rtl_get_version_fn)(OSVERSIONINFOW *);
    rtl_get_version_fn get_version = ntdll
        ? (rtl_get_version_fn)(void *)GetProcAddress(ntdll, "RtlGetVersion") : NULL;
    LONG version_status = get_version ? get_version(&version) : -1;
    fprintf(stderr, "environment=processor_architecture:%u processor_level:%u processor_revision:%u "
            "active_processor_mask:%llu\n", system.wProcessorArchitecture, system.wProcessorLevel,
            system.wProcessorRevision, (unsigned long long)(uintptr_t)system.dwActiveProcessorMask);
    log_processor_name();
    fprintf(stderr, "environment=architecture:%s os_version:%lu.%lu build:%lu os_status:%ld "
            "page_size:%lu processors:%lu physical_memory_mib:%llu available_memory_mib:%llu "
            "display:%dx%d dpi:%u\n",
            architecture, version.dwMajorVersion, version.dwMinorVersion, version.dwBuildNumber,
            version_status, system.dwPageSize, system.dwNumberOfProcessors,
            (unsigned long long)(memory_ok ? memory.ullTotalPhys >> 20 : 0),
            (unsigned long long)(memory_ok ? memory.ullAvailPhys >> 20 : 0),
            GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN), GetDpiForSystem());
#if defined(__x86_64__) || defined(_M_X64)
    fprintf(stderr, "environment=cpu_features sse2=%d ssse3=%d sse4_1=%d sse4_2=%d xsave=%d avx=%d avx2=%d avx512f=%d\n",
            IsProcessorFeaturePresent(PF_XMMI64_INSTRUCTIONS_AVAILABLE),
            IsProcessorFeaturePresent(PF_SSSE3_INSTRUCTIONS_AVAILABLE),
            IsProcessorFeaturePresent(PF_SSE4_1_INSTRUCTIONS_AVAILABLE),
            IsProcessorFeaturePresent(PF_SSE4_2_INSTRUCTIONS_AVAILABLE),
            IsProcessorFeaturePresent(PF_XSAVE_ENABLED),
            IsProcessorFeaturePresent(PF_AVX_INSTRUCTIONS_AVAILABLE),
            IsProcessorFeaturePresent(PF_AVX2_INSTRUCTIONS_AVAILABLE),
            IsProcessorFeaturePresent(PF_AVX512F_INSTRUCTIONS_AVAILABLE));
#elif defined(__aarch64__) || defined(_M_ARM64)
    fprintf(stderr, "environment=cpu_features arm_v8=%d neon=%d crypto=%d crc32=%d\n",
            IsProcessorFeaturePresent(PF_ARM_V8_INSTRUCTIONS_AVAILABLE),
            IsProcessorFeaturePresent(PF_ARM_NEON_INSTRUCTIONS_AVAILABLE),
            IsProcessorFeaturePresent(PF_ARM_V8_CRYPTO_INSTRUCTIONS_AVAILABLE),
            IsProcessorFeaturePresent(PF_ARM_V8_CRC32_INSTRUCTIONS_AVAILABLE));
#endif
    DISPLAY_DEVICEW display = {.cb = sizeof(display)};
    for (DWORD index = 0; EnumDisplayDevicesW(NULL, index, &display, 0) && index < 8; ++index) {
        if (display.StateFlags & DISPLAY_DEVICE_ATTACHED_TO_DESKTOP) log_device_name(display.DeviceString);
        display.cb = sizeof(display);
    }
    ULARGE_INTEGER available = {0}, total = {0}, free_bytes = {0};
    if (GetDiskFreeSpaceExW(L".", &available, &total, &free_bytes))
        fprintf(stderr, "environment=disk_install_available_mib:%llu disk_install_free_mib:%llu "
                "disk_install_total_mib:%llu\n",
                (unsigned long long)(available.QuadPart >> 20),
                (unsigned long long)(free_bytes.QuadPart >> 20),
                (unsigned long long)(total.QuadPart >> 20));
    WCHAR temporary[MAX_PATH];
    DWORD temporary_length = GetTempPathW(ARRAYSIZE(temporary), temporary);
    if (temporary_length && temporary_length < ARRAYSIZE(temporary) &&
        GetDiskFreeSpaceExW(temporary, &available, &total, &free_bytes))
        fprintf(stderr, "environment=disk_temp_available_mib:%llu disk_temp_free_mib:%llu "
                "disk_temp_total_mib:%llu\n",
                (unsigned long long)(available.QuadPart >> 20),
                (unsigned long long)(free_bytes.QuadPart >> 20),
                (unsigned long long)(total.QuadPart >> 20));
    PROCESS_MEMORY_COUNTERS_EX process = {.cb = sizeof(process)};
    if (GetProcessMemoryInfo(GetCurrentProcess(), (PROCESS_MEMORY_COUNTERS *)&process, sizeof(process)))
        fprintf(stderr, "environment=process_working_set_mib:%llu process_peak_working_set_mib:%llu "
                "process_private_mib:%llu\n",
                (unsigned long long)(process.WorkingSetSize >> 20),
                (unsigned long long)(process.PeakWorkingSetSize >> 20),
                (unsigned long long)(process.PrivateUsage >> 20));
    else
        fprintf(stderr, "environment=process_memory_query_error:%lu\n", (unsigned long)GetLastError());
}

static void log_runtime_resources(void)
{
    PROCESS_MEMORY_COUNTERS_EX process = {.cb = sizeof(process)};
    MEMORYSTATUSEX memory = {.dwLength = sizeof(memory)};
    BOOL process_ok = GetProcessMemoryInfo(GetCurrentProcess(), (PROCESS_MEMORY_COUNTERS *)&process, sizeof(process));
    BOOL memory_ok = GlobalMemoryStatusEx(&memory);
    fprintf(stderr, "telemetry=runtime elapsed_ms:%llu process_working_set_mib:%llu "
            "process_peak_working_set_mib:%llu process_private_mib:%llu system_available_mib:%llu "
            "process_status:%s system_status:%s\n",
            (unsigned long long)(GetTickCount64() - session_started),
            (unsigned long long)(process_ok ? process.WorkingSetSize >> 20 : 0),
            (unsigned long long)(process_ok ? process.PeakWorkingSetSize >> 20 : 0),
            (unsigned long long)(process_ok ? process.PrivateUsage >> 20 : 0),
            (unsigned long long)(memory_ok ? memory.ullAvailPhys >> 20 : 0),
            process_ok ? "ok" : "failed", memory_ok ? "ok" : "failed");
    fflush(stderr);
}

static BOOL log_file_metadata(const char *label, const WCHAR *path)
{
    WIN32_FILE_ATTRIBUTE_DATA info;
    const BOOL found = GetFileAttributesExW(path, GetFileExInfoStandard, &info);
    const DWORD error = found ? ((info.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) ? ERROR_DIRECTORY : ERROR_SUCCESS)
                              : GetLastError();
    if (!found || error != ERROR_SUCCESS) {
        fprintf(stderr, "input=%s status=missing win32_error=%lu\n", label, (unsigned long)error);
        return FALSE;
    }
    ULARGE_INTEGER size = {.HighPart = info.nFileSizeHigh, .LowPart = info.nFileSizeLow};
    fprintf(stderr, "input=%s status=present size_bytes=%llu\n", label, (unsigned long long)size.QuadPart);
    return TRUE;
}

static void update_lifecycle(void);

static void update_startup(HWND hwnd)
{
    const char *frame = shuttle_first_frame();
    if (frame && !*frame && !first_frame_logged) {
        first_frame_logged = 1;
        fprintf(stderr, "stage=14-first-frame status=ok elapsed_ms=%llu\n",
                (unsigned long long)(GetTickCount64() - session_started));
        fflush(stderr);
    }
    if (frame && *frame) {
        KillTimer(hwnd, 1);
        fprintf(stderr, "stage=14-first-frame status=failed elapsed_ms=%llu detail=%s\n",
                (unsigned long long)(GetTickCount64() - session_started), frame);
        fflush(stderr);
        PostQuitMessage(1);
        return;
    }
    if (worker_done && frame) {
#if !defined(__x86_64__)
        KillTimer(hwnd, 1);
#endif
        ready = 1;
        fprintf(stderr, "stage=15-window-ready status=ok elapsed_ms=%llu\n",
                (unsigned long long)(GetTickCount64() - session_started));
        if (shuttle_consent_visible())
            fprintf(stderr, "stage=15-first-run-ui status=visible elapsed_ms=%llu\n",
                    (unsigned long long)(GetTickCount64() - session_started));
        fflush(stderr);
        log_runtime_resources();
        SetWindowTextW(hwnd, L"PvZ 2 SHUTTLE 26.11.1");
        if (close_pending) PostMessageW(hwnd, WM_CLOSE, 0, 0);
        else update_lifecycle();
        return;
    }
    WCHAR text[160] = L"PvZ 2 SHUTTLE  ·  正在启动游戏…";
#if defined(__x86_64__)
    unsigned long long done, total;
    int running;
    tl_x64_progress(&done, &total, NULL, NULL, &running);
    if (getenv("SHUTTLE_AOT_DIR") || (getenv("TL_X64_CACHE_ONLY") && strcmp(getenv("TL_X64_CACHE_ONLY"), "0")))
        wcscpy(text, L"正在校验并加载预编译游戏代码…");
    else if (running && total && done >= total)
        wcscpy(text, L"正在链接并加载游戏代码…");
    else if (running && total)
        swprintf(text, ARRAYSIZE(text), L"正在转换游戏代码  %u%%  ·  首次启动可能需要几分钟",
                 (unsigned)(100.0 * done / total));
    else if (running)
        wcscpy(text, L"正在准备游戏代码  ·  首次启动可能需要几分钟");
#endif
    if (wcscmp(text, loading)) {
        wcscpy(loading, text);
        SetWindowTextW(hwnd, loading);
        InvalidateRect(hwnd, NULL, FALSE);
    }
}

static DWORD game_window_style(void)
{
    return WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX | WS_MAXIMIZEBOX | WS_THICKFRAME;
}

static void client_to_game(float *x, float *y, int width, int height)
{
    if (width <= 0 || height <= 0) return;
    *x *= 1280.0f / (float)width;
    *y *= 720.0f / (float)height;
}

static DWORD WINAPI start_game(void *unused)
{
    (void)unused;
    ULONGLONG started = stage_begin("12-audio");
    tl_audio_install();
    stage_end("12-audio", started, "ok", NULL);
    started = stage_begin("09-core-initialization");
    int ok = tl_pvz2_start(&config);
    stage_end("09-core-initialization", started, ok ? "ok" : "failed", ok ? NULL : shuttle_startup_error());
    log_runtime_resources();
    if (!ok) fprintf(stderr, "SHUTTLE startup failure: %s\n", shuttle_startup_error());
    else {
        started = stage_begin("13-game-loop");
        ok = tl_pvz2_run();
        stage_end("13-game-loop", started, ok ? "ok" : "failed", ok ? NULL : "runtime returned failure");
        if (!ok) fprintf(stderr, "SHUTTLE game run failed after initialization\n");
        else fprintf(stderr, "SHUTTLE startup worker: ready\n");
    }
    PostMessageW(window, WM_APP, ok, 0);
    return 0;
}

static void send_codepoint(UINT32 codepoint)
{
    WCHAR text[2];
    int length = 1;
    if (codepoint <= 0xffff) {
        text[0] = (WCHAR)codepoint;
    } else {
        codepoint -= 0x10000;
        text[0] = (WCHAR)(0xd800 + (codepoint >> 10));
        text[1] = (WCHAR)(0xdc00 + (codepoint & 0x3ff));
        length = 2;
    }
    char utf8[5];
    int bytes = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, text, length,
                                    utf8, sizeof(utf8) - 1, NULL, NULL);
    if (!bytes) return;
    utf8[bytes] = '\0';
    tl_pvz2_text_action(0, utf8);
}

static void send_text_unit(WCHAR input)
{
    if (input >= 0xD800 && input <= 0xDBFF) {
        pending_high_surrogate = input;
        return;
    }
    if (input >= 0xDC00 && input <= 0xDFFF) {
        if (pending_high_surrogate) {
            UINT32 codepoint = 0x10000 +
                (((UINT32)pending_high_surrogate - 0xD800) << 10) + input - 0xDC00;
            pending_high_surrogate = 0;
            send_codepoint(codepoint);
        }
        return;
    }

    if (pending_high_surrogate) {
        pending_high_surrogate = 0;
        send_codepoint(0xfffd);
    }
    send_codepoint(input);
}

static void dismiss_text_input(void)
{
    pending_high_surrogate = 0;
    if (ready && tl_pvz2_keyboard_showing()) tl_pvz2_keyboard_dismissed();
}

static void send_touch(int phase, LPARAM position)
{
    if (!ready) return;
    last_touch_x = (float)GET_X_LPARAM(position);
    last_touch_y = (float)GET_Y_LPARAM(position);
    RECT client;
    if (GetClientRect(window, &client))
        client_to_game(&last_touch_x, &last_touch_y,
                       client.right - client.left, client.bottom - client.top);
    tl_pvz2_touch(phase, 0, last_touch_x, last_touch_y);
}

static void send_game_touch(int phase, POINT point)
{
    if (!ready) return;
    last_touch_x = (float)point.x;
    last_touch_y = (float)point.y;
    tl_pvz2_touch(phase, 0, last_touch_x, last_touch_y);
}

static void cancel_touch(void)
{
    if (!touch_down) return;
    touch_down = 0;
    touch_key = 0;
    if (ready) tl_pvz2_touch(4, 0, last_touch_x, last_touch_y);
}

static void cancel_input(HWND hwnd)
{
    cancel_touch();
    if (GetCapture() == hwnd) ReleaseCapture();
    dismiss_text_input();
}

static void update_lifecycle(void)
{
    int background = !app_active || window_minimized;
    if (!ready || background == guest_in_background) return;
    guest_in_background = background;
    if (background) tl_pvz2_lifecycle_background();
    else tl_pvz2_lifecycle_foreground();
}

static int shortcut_tap(HWND hwnd, WPARAM key, LPARAM flags)
{
    if (!ready || touch_down || !app_active || window_minimized ||
        GetFocus() != hwnd || tl_pvz2_keyboard_showing() ||
        GetKeyState(VK_CONTROL) < 0 || GetKeyState(VK_SHIFT) < 0 ||
        GetKeyState(VK_MENU) < 0) return 0;
    if (key == 'A') {
        if (!(flags & (1L << 30))) tl_pvz2_request_collect_sun();
        return 1;
    }
    POINT point;
    if (key == VK_RETURN) {
        RECT client;
        if (!GetCursorPos(&point) || !ScreenToClient(hwnd, &point) ||
            !GetClientRect(hwnd, &client) || !PtInRect(&client, point)) return 0;
    } else {
        BattlePoint tap;
        if (!battle_tap((unsigned)key, &tap)) return 0;
        point = (POINT){tap.x, tap.y};
    }
    if (!(flags & (1L << 30))) {
        touch_down = 1;
        touch_key = key;
        if (key == VK_RETURN) send_touch(0, MAKELPARAM(point.x, point.y));
        else send_game_touch(0, point);
    }
    return 1;
}

static LRESULT CALLBACK handle(HWND hwnd, UINT msg, WPARAM w, LPARAM l)
{
    switch (msg) {
    case WM_TIMER:
#if defined(__x86_64__)
        if (w == 1 && ready && shuttle_guest_failed()) {
            KillTimer(hwnd, 1);
            fprintf(stderr, "stage=13-game-loop status=failed elapsed_ms=%llu detail=guest_fault_after_startup\n",
                    (unsigned long long)(GetTickCount64() - session_started));
            fflush(stderr);
            PostQuitMessage(1);
            return 0;
        }
#endif
        if (w == 1 && !ready) update_startup(hwnd);
        else if (w == 2) log_runtime_resources();
        return 0;
    case WM_PAINT:
        if (!ready && !shuttle_first_frame()) {
            PAINTSTRUCT ps;
            HDC dc = BeginPaint(hwnd, &ps);
            RECT area;
            GetClientRect(hwnd, &area);
            SetDCBrushColor(dc, RGB(34, 39, 50));
            FillRect(dc, &area, (HBRUSH)GetStockObject(DC_BRUSH));
            SetBkMode(dc, TRANSPARENT);
            SetTextColor(dc, RGB(255, 225, 139));
            SelectObject(dc, GetStockObject(DEFAULT_GUI_FONT));
            DrawTextW(dc, loading, -1, &area, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
            EndPaint(hwnd, &ps);
            return 0;
        }
        break;
    case SHUTTLE_WM_CONSENT_REQUEST:
        cancel_input(hwnd);
        shuttle_consent_dispatch();
        return 0;
    case WM_APP:
        if (!w) { PostQuitMessage(1); return 0; }
        worker_done = 1;
        update_startup(hwnd);
        return 0;
    case WM_KEYDOWN:
        if (shuttle_consent_visible()) break;
        if (ready && w == VK_ESCAPE) {
            if (l & (1L << 30)) return 0; /* One Back action for each press. */
            if (tl_pvz2_keyboard_showing()) dismiss_text_input();
            else tl_pvz2_request_escape();
            return 0;
        }
        if (shortcut_tap(hwnd, w, l)) return 0;
        break;
    case WM_KEYUP:
        if (touch_key && w == touch_key) {
            touch_key = 0;
            touch_down = 0;
            tl_pvz2_touch(3, 0, last_touch_x, last_touch_y);
            return 0;
        }
        break;
    case WM_CHAR: /* DefWindowProcW also routes committed WM_IME_CHAR here. */
        if (!ready || shuttle_consent_visible() || !tl_pvz2_keyboard_showing()) {
            pending_high_surrogate = 0;
            return 0;
        }
        if (w == '\b') {
            pending_high_surrogate = 0;
            tl_pvz2_text_action(3, "");
            return 0;
        }
        if (w == '\r') {
            dismiss_text_input();
            tl_pvz2_key(66, 1);
            tl_pvz2_key(66, 0);
            return 0;
        }
        if (w >= 0x20 && w != 0x7f && w <= 0xffff) send_text_unit((WCHAR)w);
        return 0;
    case WM_UNICHAR:
        if (w == UNICODE_NOCHAR) return TRUE;
        if (!ready || shuttle_consent_visible() || !tl_pvz2_keyboard_showing() || w < 0x20 ||
            w == 0x7f || w > 0x10ffff ||
            (w >= 0xd800 && w <= 0xdfff)) return 0;
        pending_high_surrogate = 0;
        send_codepoint((UINT32)w);
        return 0;
    case WM_LBUTTONDOWN:
        if (ready && !touch_down && !shuttle_consent_visible()) {
            dismiss_text_input();
            SetCapture(hwnd);
            touch_down = 1;
            send_touch(0, l);
        }
        return 0;
    case WM_MOUSEMOVE:
        if (ready && touch_down && GetCapture() == hwnd)
            send_touch(1, l);
        return 0;
    case WM_LBUTTONUP:
        if (touch_down && !touch_key) {
            touch_down = 0;
            send_touch(3, l);
            if (GetCapture() == hwnd) ReleaseCapture();
        }
        return 0;
    case WM_CANCELMODE:
        cancel_touch();
        if (GetCapture() == hwnd) ReleaseCapture();
        break;
    case WM_CAPTURECHANGED:
        cancel_touch();
        return 0;
    case WM_ACTIVATEAPP:
        app_active = w != 0;
        if (!app_active) cancel_input(hwnd);
        update_lifecycle();
        return 0;
    case WM_SIZE:
        window_minimized = w == SIZE_MINIMIZED;
        if (window_minimized) cancel_input(hwnd);
        update_lifecycle();
        shuttle_consent_fit();
        break;
    case WM_MOVE:
        shuttle_consent_fit();
        break;
    case WM_KILLFOCUS:
        cancel_input(hwnd);
        return 0;
    case WM_CLOSE:
        shuttle_consent_detach();
        if (!ready && game_worker) {
            close_pending = 1;
            return 0;
        }
        app_active = 0;
        cancel_input(hwnd);
        update_lifecycle();
        DestroyWindow(hwnd);
        return 0;
    case WM_DESTROY:
        KillTimer(hwnd, 1);
        KillTimer(hwnd, 2);
        shuttle_consent_detach();
        shuttle_clear_window_icon(hwnd);
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, w, l);
}

static char *utf8_from_wide_argument(const WCHAR *argument)
{
    int bytes = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, argument, -1,
                                    NULL, 0, NULL, NULL);
    if (bytes <= 0) return NULL;
    char *utf8 = malloc((size_t)bytes);
    if (!utf8) return NULL;
    if (!WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, argument, -1,
                             utf8, bytes, NULL, NULL)) {
        free(utf8);
        return NULL;
    }
    return utf8;
}

static int shuttle_window_run(int argc, char **argv)
{
    if (argc == 2 && !strcmp(argv[1], "--write-app-icon")) return shuttle_write_app_icon();
#if defined(__x86_64__)
    if (argc == 2 && !strcmp(argv[1], "--verify-aot")) {
        unsigned count = shuttle_verify_aot("game-data/aot", "shuttle.apk");
        if (!count) {
            fputs("AOT-002: signed AOT validation failed; repair the installed components\n", stderr);
            return 1;
        }
        fprintf(stderr, "stage=06-aot status=verified functions=%u\n", count);
        return 0;
    }
#endif
    if (argc != 5) {
        fprintf(stderr, "usage: shuttle-window <APK> <data dir> <EGL dll> <GLESv2 dll>\n");
        return 2;
    }
    /* ANGLE, Win32 input and the embedded form share physical client pixels. */
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    setvbuf(stdout, NULL, _IONBF, 0);
    setvbuf(stderr, NULL, _IONBF, 0);
    session_started = GetTickCount64();
    fprintf(stderr, "SHUTTLE diagnostics-2 Windows session started tick_ms=%llu pid=%lu\n",
            (unsigned long long)session_started, (unsigned long)GetCurrentProcessId());
    ULONGLONG environment_started = stage_begin("02-environment");
#if defined(_M_ARM64) || defined(__aarch64__)
    const char *architecture = "arm64";
#else
    const char *architecture = "x64";
    char host_digest[65];
    fprintf(stderr, "environment=host_sha256:%s\n",
            shuttle_host_digest(host_digest) ? host_digest : "unavailable");
#endif
    log_environment(architecture);
    stage_end("02-environment", environment_started, "ok", NULL);
    ULONGLONG started = stage_begin("07-memory-runtime");
    tl_win_install_crash_handler();
    const char *jni_trace = getenv("SHUTTLE_JNI_TRACE");
    if (jni_trace) tl_jni_set_trace(atoi(jni_trace));
    char error[320] = "";
    int runtime_ready = tl_xmem_open((size_t)1536 << 20, error, sizeof error);
    stage_end("07-memory-runtime", started, runtime_ready ? "ok" : "failed", runtime_ready ? "reserved_mib=1536" : error);
#if defined(__x86_64__)
    if (runtime_ready) {
        started = stage_begin("08-translation-runtime");
        runtime_ready = tl_x64_open(error, sizeof error);
        stage_end("08-translation-runtime", started, runtime_ready ? "ok" : "failed",
                  runtime_ready ? "release_aot_or_development_runtime" : error);
    }
#else
    fprintf(stderr, "stage=08-translation-runtime status=not-applicable strategy=native-arm64\n");
#endif
    if (!runtime_ready) {
        fprintf(stderr, "Cannot initialize the game code runtime: %s\n", error);
        return 1;
    }
    HINSTANCE instance = GetModuleHandleW(NULL);
    WNDCLASSW cls = {.hInstance = instance, .lpszClassName = L"ShuttleNative26",
                     .lpfnWndProc = handle, .hCursor = LoadCursor(NULL, IDC_ARROW)};
    if (!RegisterClassW(&cls)) return 1;
    DWORD style = game_window_style();
    RECT rect = {0, 0, 1280, 720};
    if (!AdjustWindowRectExForDpi(&rect, style, FALSE, 0, GetDpiForSystem())) return 1;
    window = CreateWindowW(cls.lpszClassName, L"PvZ 2 SHUTTLE 26.11.1", style,
                           CW_USEDEFAULT, CW_USEDEFAULT, rect.right - rect.left,
                           rect.bottom - rect.top, NULL, NULL, instance, NULL);
    if (!window) return 1;
    shuttle_set_window_icon(window);
    config = (tl_ga_config){.apk_path = argv[1], .data_dir = argv[2],
        .package_name = "com.ea.game.pvz2_shu", .width = 1280, .height = 720,
        .metal_layer = window, .angle_egl = argv[3], .angle_gles = argv[4]};
    config.frame_dir = getenv("SHUTTLE_FRAME_DIR");
    config.frame_every = getenv("SHUTTLE_LATEST_FRAME") ? -30 : 30;
    ULONGLONG input_stage = GetTickCount64();
    const BOOL apk_present = log_file_metadata("apk", L"shuttle.apk");
    const BOOL obb_present = log_file_metadata("obb", L"game-data\\sdcard\\Android\\obb\\com.ea.game.pvz2_shu\\main.460.com.ea.game.pvz2_shu.obb");
    const BOOL egl_present = GetFileAttributesW(L"libEGL.dll") != INVALID_FILE_ATTRIBUTES;
    const BOOL gles_present = GetFileAttributesW(L"libGLESv2.dll") != INVALID_FILE_ATTRIBUTES;
    fprintf(stderr, "stage=03-inputs status=%s duration_ms=%llu apk_present=%d obb_present=%d "
            "data_directory_argument_present=%d egl_present=%d gles_present=%d\n",
            apk_present && obb_present && egl_present && gles_present ? "ready" : "incomplete",
            (unsigned long long)(GetTickCount64() - input_stage), apk_present, obb_present, argv[2] != NULL,
            egl_present, gles_present);
    fprintf(stderr, "environment=display_surface:%dx%d fps_limit:%s high_resolution:%s "
            "frame_capture:%s\n", config.width, config.height,
            getenv("SHUTTLE_FPS_LIMIT") ?: "default",
            getenv("SHUTTLE_HIGH_RESOLUTION") ?: "default",
            config.frame_dir ? "enabled" : "disabled");
    HRESULT sta = CoInitializeEx(NULL, COINIT_APARTMENTTHREADED);
    fprintf(stderr, "environment=com_initialize_hresult:0x%08lx\n", (unsigned long)sta);
    if (SUCCEEDED(sta)) shuttle_consent_attach(window);
    if (!SetTimer(window, 1, 250, NULL)) {
        fprintf(stderr, "error=CORE-001 operation=startup_timer win32_error=%lu\n", (unsigned long)GetLastError());
        return 1;
    }
    if (!SetTimer(window, 2, 30000, NULL)) {
        fprintf(stderr, "error=CORE-001 operation=runtime_telemetry_timer win32_error=%lu\n",
                (unsigned long)GetLastError());
        KillTimer(window, 1);
        return 1;
    }
    ShowWindow(window, SW_SHOW);
    game_worker = CreateThread(NULL, 0, start_game, NULL, 0, NULL);
    if (!game_worker) {
        fprintf(stderr, "error=CORE-001 operation=create_game_thread win32_error=%lu\n",
                (unsigned long)GetLastError());
        fflush(stderr);
        DestroyWindow(window);
        if (SUCCEEDED(sta)) CoUninitialize();
        return 1;
    }
    MSG message;
    int status;
    while ((status = GetMessageW(&message, NULL, 0, 0)) > 0) {
        TranslateMessage(&message);
        DispatchMessageW(&message);
    }
    /* A failed GL thread may leave the game worker waiting for a surface. */
    if (!worker_done && status == 0 && message.wParam) ExitProcess(1);
    if (IsWindow(window)) DestroyWindow(window);
    WaitForSingleObject(game_worker, INFINITE);
    CloseHandle(game_worker);
    game_worker = NULL;
    if (SUCCEEDED(sta)) CoUninitialize();
    return status < 0 ? 1 : (int)message.wParam;
}

int main(int crt_argc, char **crt_argv)
{
    if (crt_argc == 3 && !strcmp(crt_argv[1], "--watch-session")) return shuttle_watch(crt_argv[2]);
    if (crt_argc != 5) return shuttle_window_run(crt_argc, crt_argv);
    int argc = 0;
    WCHAR **wide_argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    if (!wide_argv || argc != crt_argc) {
        fprintf(stderr, "Cannot read the Unicode command line.\n");
        if (wide_argv) LocalFree(wide_argv);
        return 2;
    }
    /* The game-data helpers consume UTF-8. APK and DLL loaders retain the
       encoding supplied by the Windows CRT and existing file APIs. */
    char *utf8_data_dir = utf8_from_wide_argument(wide_argv[2]);
    if (!utf8_data_dir) {
        fprintf(stderr, "Cannot convert a command-line argument to UTF-8.\n");
        LocalFree(wide_argv);
        return 2;
    }
    char *argv[5] = {crt_argv[0], crt_argv[1], utf8_data_dir, crt_argv[3], crt_argv[4]};
    shuttle_session_start(NULL);
    int result = shuttle_window_run(argc, argv);
    shuttle_session_end(result != 0);
    free(utf8_data_dir);
    LocalFree(wide_argv);
    return result;
}
