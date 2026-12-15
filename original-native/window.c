/* SPDX-License-Identifier: GPL-2.0-or-later
 * Development host for the SHUTTLE JNI and display bring-up.
 */
#include <windows.h>
#include <windowsx.h>
#include <objbase.h>
#include <shellapi.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "consent-host.h"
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
static WCHAR loading[160] = L"PvZ 2 SHUTTLE  ·  正在启动游戏…";

static void update_lifecycle(void);

static void update_startup(HWND hwnd)
{
    const char *frame = shuttle_first_frame();
    if (frame && *frame) {
        KillTimer(hwnd, 1);
        fprintf(stderr, "Display startup failed at %s\n", frame);
        PostQuitMessage(1);
        return;
    }
    if (worker_done && frame) {
        KillTimer(hwnd, 1);
        ready = 1;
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
    if (running && total && done >= total)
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
    tl_audio_install();
    int ok = tl_pvz2_start(&config);
    if (!ok) fprintf(stderr, "SHUTTLE startup failure: %s\n", shuttle_startup_error());
    else if (!(ok = tl_pvz2_run())) fprintf(stderr, "SHUTTLE game run failed after initialization\n");
    else fprintf(stderr, "SHUTTLE startup worker: ready\n");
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
        if (w == 1 && !ready) update_startup(hwnd);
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
    if (argc != 5) {
        fprintf(stderr, "usage: shuttle-window <APK> <data dir> <EGL dll> <GLESv2 dll>\n");
        return 2;
    }
    /* ANGLE, Win32 input and the embedded form share physical client pixels. */
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    setvbuf(stdout, NULL, _IONBF, 0);
    tl_win_install_crash_handler();
    const char *jni_trace = getenv("SHUTTLE_JNI_TRACE");
    if (jni_trace) tl_jni_set_trace(atoi(jni_trace));
    char error[320] = "";
    int runtime_ready = tl_xmem_open((size_t)1536 << 20, error, sizeof error);
#if defined(__x86_64__)
    if (runtime_ready) runtime_ready = tl_x64_open(error, sizeof error);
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
    HRESULT sta = CoInitializeEx(NULL, COINIT_APARTMENTTHREADED);
    if (SUCCEEDED(sta)) shuttle_consent_attach(window);
    if (!SetTimer(window, 1, 250, NULL)) return 1;
    ShowWindow(window, SW_SHOW);
    game_worker = CreateThread(NULL, 0, start_game, NULL, 0, NULL);
    if (!game_worker) {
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
    int result = shuttle_window_run(argc, argv);
    free(utf8_data_dir);
    LocalFree(wide_argv);
    return result;
}
