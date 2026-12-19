import os
from pathlib import Path
import subprocess
import tempfile
import unittest


ROOT = Path(__file__).resolve().parent
BUILD = Path(os.environ.get("SHUTTLE_BUILD_DIR", ROOT / "build")).resolve()
UPSTREAM = BUILD / "Reflourished-Darwin-9e78183476ededd1f14e5ae83b96f906c4d1052f" / "runtime"
CLANG = BUILD / "msys" / "clang64" / "bin" / "clang.exe"

HARNESS = r'''
#include <windows.h>
static POINT cursor_screen;
static BOOL test_cursor_position(POINT *point)
{
    *point = cursor_screen;
    return TRUE;
}
#define GetCursorPos test_cursor_position
#define main shuttle_window_main
#include "window.c"
void shuttle_session_start(const char *folder) { (void)folder; }
void shuttle_session_end(int failed) { (void)failed; }
int shuttle_watch(const char *pid) { (void)pid; return 2; }
#undef main
#undef GetCursorPos

static int keyboard_up;
static int text_count;
static int text_actions[8];
static char text_values[8][64];
static int key_count;
static int keycodes[8];
static int key_downs[8];
static int escape_count;
static int collect_count;
static int dismissed_count;
static int touch_count;
static int touch_phases[8];
static float touch_x[8];
static float touch_y[8];
static int background_count;
static int foreground_count;

void tl_win_install_crash_handler(void) { }
void tl_audio_install(void) { }
int shuttle_write_app_icon(void) { return 1; }
void tl_jni_set_trace(int trace) { (void)trace; }
bool tl_xmem_open(size_t size, char *error, size_t capacity)
{
    (void)size; (void)error; (void)capacity; return 1;
}
bool tl_x64_open(char *error, size_t capacity)
{
    (void)error; (void)capacity; return 1;
}
bool tl_pvz2_start(const tl_ga_config *config) { (void)config; return true; }
bool tl_pvz2_run(void) { return true; }
const char *shuttle_startup_error(void) { return "fixture"; }
static int guest_fault;
int shuttle_guest_failed(void) { return guest_fault; }
int shuttle_host_digest(char hex[65]) { (void)hex; return 0; }
unsigned shuttle_verify_aot(const char *dir, const char *apk) { (void)dir; (void)apk; return 0; }
static unsigned progress = 300;
static const char *frame = "";
const char *shuttle_first_frame(void) { return frame; }
void tl_x64_progress(unsigned long long *done, unsigned long long *total,
                     unsigned long long *functions, unsigned long long *count, int *running)
{
    *done = progress;
    *total = 600;
    *running = 1;
}

void tl_pvz2_touch(int phase, int id, float x, float y)
{
    (void)id;
    if (touch_count < 8) {
        touch_phases[touch_count] = phase;
        touch_x[touch_count] = x;
        touch_y[touch_count] = y;
    }
    touch_count++;
}

void tl_pvz2_text_action(int action, const char *utf8)
{
    if (text_count < 8) {
        text_actions[text_count] = action;
        snprintf(text_values[text_count], sizeof(text_values[0]), "%s", utf8);
    }
    text_count++;
}

void tl_pvz2_key(int keycode, int down)
{
    if (key_count < 8) {
        keycodes[key_count] = keycode;
        key_downs[key_count] = down;
    }
    key_count++;
}

int tl_pvz2_keyboard_showing(void) { return keyboard_up; }
void tl_pvz2_keyboard_dismissed(void) { dismissed_count++; keyboard_up = 0; }
void tl_pvz2_request_escape(void) { escape_count++; }
void tl_pvz2_request_collect_sun(void) { collect_count++; }
void tl_pvz2_lifecycle_background(void) { background_count++; }
void tl_pvz2_lifecycle_foreground(void) { foreground_count++; }

static int make_test_window(void)
{
    HINSTANCE instance = GetModuleHandleW(NULL);
    WNDCLASSW cls = { .hInstance = instance, .lpszClassName = L"ShuttleInputTest",
                      .lpfnWndProc = handle };
    if (!RegisterClassW(&cls) && GetLastError() != ERROR_CLASS_ALREADY_EXISTS) return 1;
    DWORD style = game_window_style();
    RECT rect = {0, 0, 1280, 720};
    if (!AdjustWindowRect(&rect, style, FALSE)) return 2;
    window = CreateWindowW(cls.lpszClassName, L"input test", style,
                           0, 0, rect.right - rect.left, rect.bottom - rect.top,
                           NULL, NULL, instance, NULL);
    if (!window) return 2;
    ready = 1;
    return 0;
}

static int test_maximize_and_stretched_coordinates(void)
{
    LONG_PTR style = GetWindowLongPtrW(window, GWL_STYLE);
    if (!(style & WS_MAXIMIZEBOX) || !(style & WS_THICKFRAME)) return 80;

    ShowWindow(window, SW_MAXIMIZE);
    if (!IsZoomed(window)) return 81;
    ShowWindow(window, SW_RESTORE);
    if (IsZoomed(window)) return 82;

    float x = 800.0f, y = 450.0f;
    client_to_game(&x, &y, 1600, 900);
    if (x != 640.0f || y != 360.0f) return 83;

    return 0;
}

static int test_text(void)
{
    keyboard_up = 1;
    SendMessageW(window, WM_CHAR, 'A', 0);
    SendMessageW(window, WM_CHAR, 0x4e2d, 0);
    SendMessageW(window, WM_CHAR, 0xd83d, 0);
    SendMessageW(window, WM_CHAR, 0xde00, 0);
    SendMessageW(window, WM_UNICHAR, 0x1f680, 0);
    SendMessageW(window, WM_IME_CHAR, 0x6587, 1);
    MSG queued;
    while (PeekMessageW(&queued, window, 0, 0, PM_REMOVE)) DispatchMessageW(&queued);
    if (text_count != 5) return 10;
    if (text_actions[0] != 0 || strcmp(text_values[0], "A") != 0) return 11;
    if (strcmp(text_values[1], "\xe4\xb8\xad") != 0) return 12;
    if (strcmp(text_values[2], "\xf0\x9f\x98\x80") != 0) return 13;
    if (strcmp(text_values[3], "\xf0\x9f\x9a\x80") != 0) return 14;
    if (strcmp(text_values[4], "\xe6\x96\x87") != 0) return 15;
    keyboard_up = 0;
    SendMessageW(window, WM_CHAR, 'B', 0);
    return text_count == 5 ? 0 : 16;
}

static int test_keys(void)
{
    keyboard_up = 1;
    SendMessageW(window, WM_CHAR, L'\b', 0);
    SendMessageW(window, WM_CHAR, L'\r', 0);
    if (text_count != 1 || text_actions[0] != 3 || text_values[0][0] != '\0') return 20;
    if (key_count != 2 || keycodes[0] != 66 || key_downs[0] != 1 ||
        keycodes[1] != 66 || key_downs[1] != 0) return 21;
    if (dismissed_count != 1 || escape_count != 0) return 22;

    keyboard_up = 1;
    SendMessageW(window, WM_KEYDOWN, VK_ESCAPE, 1);
    SendMessageW(window, WM_CHAR, VK_ESCAPE, 1);
    SendMessageW(window, WM_KEYDOWN, VK_ESCAPE, 1L | (1L << 30));
    if (dismissed_count != 2 || escape_count != 0 || key_count != 2) return 23;

    SendMessageW(window, WM_KEYDOWN, VK_ESCAPE, 0);
    return escape_count == 1 ? 0 : 24;
}

static int test_touch_and_focus(void)
{
    SendMessageW(window, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(21, 34));
    if (touch_count != 1 || touch_phases[0] != 0) return 30;
    SendMessageW(window, WM_MOUSEMOVE, MK_LBUTTON, MAKELPARAM(27, 41));
    if (touch_count != 2 || touch_phases[1] != 1) return 31;
    if (!ReleaseCapture()) return 32;
    if (touch_count != 3 || touch_phases[2] != 4 || touch_x[2] != 27 || touch_y[2] != 41)
        return 33;
    SendMessageW(window, WM_LBUTTONUP, 0, MAKELPARAM(27, 41));
    if (touch_count != 3) return 34;

    SendMessageW(window, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(27, 41));
    keyboard_up = 1;
    SendMessageW(window, WM_KILLFOCUS, 0, 0);
    if (touch_count != 5 || touch_phases[4] != 4 || keyboard_up || GetCapture()) return 35;
    SendMessageW(window, WM_ACTIVATEAPP, FALSE, 0);
    SendMessageW(window, WM_ACTIVATEAPP, TRUE, 0);
    if (background_count != 1 || foreground_count != 1) return 36;
    return 0;
}

static int test_battle_keys(void)
{
    ShowWindow(window, SW_SHOW);
    SetFocus(window);
    static const struct { WPARAM key; int x, y; } taps[] = {
        {'1',72,113}, {'2',72,184}, {'3',72,255}, {'4',72,326},
        {'Q',72,397}, {'W',72,468}, {'E',72,539}, {'R',72,610},
        {VK_NUMPAD1,72,113}, {VK_NUMPAD8,72,610},
        {'F',220,680}, {'D',1202,681}, {'V',1164,41}, {VK_SPACE,1236,40},
    };
    for (size_t i = 0; i < sizeof taps / sizeof taps[0]; ++i) {
        touch_count = 0;
        SendMessageW(window, WM_KEYDOWN, taps[i].key, 1);
        SendMessageW(window, WM_KEYDOWN, taps[i].key, 1L << 30);
        SendMessageW(window, WM_KEYUP, taps[i].key, 1);
        if (touch_count != 2 || touch_phases[0] != 0 || touch_phases[1] != 3 ||
            touch_x[0] != taps[i].x || touch_y[0] != taps[i].y ||
            touch_x[1] != taps[i].x || touch_y[1] != taps[i].y) return 100 + (int)i;
    }
    touch_count = 0;
    SendMessageW(window, WM_KEYDOWN, 'A', 1);
    SendMessageW(window, WM_KEYDOWN, 'A', 1L << 30);
    SendMessageW(window, WM_KEYUP, 'A', 1);
    if (collect_count != 1 || touch_count || touch_key || touch_down) return 62;
    SendMessageW(window, WM_KEYDOWN, 'D', 1);
    SendMessageW(window, WM_KEYDOWN, 'A', 1);
    SendMessageW(window, WM_KEYUP, 'A', 1);
    if (collect_count != 1 || touch_key != 'D' || !touch_down) return 63;
    SendMessageW(window, WM_KEYUP, 'D', 1);
    touch_count = 0;
    SendMessageW(window, WM_KEYDOWN, '1', 1L << 30);
    SendMessageW(window, WM_KEYDOWN, '5', 1);
    SendMessageW(window, WM_KEYDOWN, 'S', 1);
    SendMessageW(window, WM_KEYDOWN, 'P', 1);
    keyboard_up = 1;
    SendMessageW(window, WM_KEYDOWN, 'A', 1);
    SendMessageW(window, WM_KEYDOWN, 'Q', 1);
    SendMessageW(window, WM_KEYDOWN, VK_SPACE, 1);
    keyboard_up = 0;
    SendMessageW(window, WM_ACTIVATEAPP, FALSE, 0);
    SendMessageW(window, WM_KEYDOWN, 'A', 1);
    SendMessageW(window, WM_KEYDOWN, 'D', 1);
    return touch_count == 0 && collect_count == 1 ? 0 : 61;
}

static int test_enter_at_pointer(void)
{
    ShowWindow(window, SW_SHOW);
    SetFocus(window);
    cursor_screen = (POINT){17, 31};
    if (!ClientToScreen(window, &cursor_screen)) return 70;
    SendMessageW(window, WM_KEYDOWN, VK_RETURN, 1);
    SendMessageW(window, WM_KEYDOWN, VK_RETURN, 1L << 30);
    SendMessageW(window, WM_KEYUP, 'S', 1);
    if (touch_count != 1 || touch_phases[0] != 0 ||
        touch_x[0] != 17 || touch_y[0] != 31) return 71;

    cursor_screen = (POINT){-1, 31};
    if (!ClientToScreen(window, &cursor_screen)) return 72;
    SendMessageW(window, WM_KEYUP, VK_RETURN, 1);
    if (touch_count != 2 || touch_phases[1] != 3 ||
        touch_x[1] != 17 || touch_y[1] != 31) return 73;
    SendMessageW(window, WM_KEYDOWN, VK_RETURN, 1);
    SendMessageW(window, WM_KEYUP, VK_RETURN, 1);
    return touch_count == 2 ? 0 : 74;
}

static int test_first_frame(int failed)
{
    ready = 0;
    frame = NULL;
    SendMessageW(window, WM_TIMER, 1, 0);
    WCHAR title[200];
    GetWindowTextW(window, title, 200);
    if (!wcsstr(title, L"50%")) return 90;
    _putenv_s("SHUTTLE_AOT_DIR", "game-data/aot");
    SendMessageW(window, WM_TIMER, 1, 0);
    GetWindowTextW(window, title, 200);
    _putenv_s("SHUTTLE_AOT_DIR", "");
    if (wcsstr(title, L"50%") || !wcsstr(title, L"预编译")) return 95;
    progress = 600;
    SendMessageW(window, WM_TIMER, 1, 0);
    GetWindowTextW(window, title, 200);
    if (ready || wcsstr(title, L"100%") || !wcsstr(title, L"加载")) return 93;
    SendMessageW(window, WM_APP, TRUE, 0);
    if (ready) return 91;
    frame = failed ? "eglInitialize" : "";
    SendMessageW(window, WM_TIMER, 1, 0);
    if (!failed) {
        if (!ready) return 92;
        guest_fault = 1;
        SendMessageW(window, WM_TIMER, 1, 0);
    }
    MSG msg;
    while (PeekMessageW(&msg, NULL, 0, 0, PM_REMOVE)) {
        if (msg.message == WM_QUIT) return (failed ? !ready : ready) && msg.wParam ? 0 : 93;
        DispatchMessageW(&msg);
    }
    return 94;
}

static int test_startup_and_close(void)
{
    ready = 0;
    app_active = 1;
    SendMessageW(window, WM_ACTIVATEAPP, FALSE, 0);
    if (background_count != 0) return 40;
    SendMessageW(window, WM_APP, TRUE, 0);
    if (background_count != 1) return 41;
    SendMessageW(window, WM_ACTIVATEAPP, TRUE, 0);
    SendMessageW(window, WM_SIZE, SIZE_MINIMIZED, 0);
    if (foreground_count != 1 || background_count != 2) return 42;
    SendMessageW(window, WM_SIZE, SIZE_RESTORED, 0);
    if (foreground_count != 2) return 43;
    SendMessageW(window, WM_CLOSE, 0, 0);
    return background_count == 3 && !IsWindow(window) ? 0 : 44;
}

static int test_close_during_startup(void)
{
    ready = 0;
    game_worker = GetCurrentThread();
    SendMessageW(window, WM_CLOSE, 0, 0);
    if (!IsWindow(window) || background_count) return 45;
    SendMessageW(window, WM_APP, TRUE, 0);
    MSG message;
    while (PeekMessageW(&message, window, 0, 0, PM_REMOVE)) DispatchMessageW(&message);
    return background_count == 1 && !IsWindow(window) ? 0 : 46;
}

struct consent_result {
    int count;
    int kinds[4];
    char values[4][80];
};

static void record_consent(int kind, const char *value, void *opaque)
{
    struct consent_result *result = opaque;
    if (result->count < 4) {
        result->kinds[result->count] = kind;
        snprintf(result->values[result->count], sizeof(result->values[0]),
                 "%s", value ? value : "");
    }
    result->count++;
}

static DWORD WINAPI request_consent(void *opaque)
{
    char html[] = "<html>test</html>";
    char config[] = "{}";
    shuttle_show_consent(html, config, record_consent, opaque);
    memset(html, 'x', sizeof(html) - 1);
    memset(config, 'x', sizeof(config) - 1);
    return 0;
}

static int test_consent(void)
{
    struct consent_result result = {0};
    struct consent_result concurrent = {0};
    if (FAILED(CoInitializeEx(NULL, COINIT_APARTMENTTHREADED))) return 50;
    shuttle_consent_attach(window);
    HANDLE worker = CreateThread(NULL, 0, request_consent, &result, 0, NULL);
    if (!worker) return 51;
    DWORD completed = WaitForSingleObject(worker, 1000);
    CloseHandle(worker);
    if (completed != WAIT_OBJECT_0 || result.count) return 52;
    shuttle_show_consent("<html>test</html>", "{}", record_consent, &concurrent);
    if (concurrent.count != 1 || concurrent.kinds[0] != SHUTTLE_CONSENT_CLOSED) return 53;

    MSG message;
    while (PeekMessageW(&message, window, 0, 0, PM_REMOVE)) DispatchMessageW(&message);
    HMODULE dll = GetModuleHandleW(L"shuttle-consent.dll");
    if (!dll) return 54;
    void (WINAPI *emit)(const char *) = (void *)GetProcAddress(dll, "test_emit");
    if (!emit) return 55;
    emit("consent://consent/?action=event&status=EXAMPLE%2Bevent");
    emit("consent://consent/?action=dismiss&status=%7B%22name%22%3A%22%E4%B8%AD%26%25%22%7D");
    emit("consent://consent/?action=event&status=stale");
    if (result.count != 2 || result.kinds[0] != SHUTTLE_CONSENT_EVENT ||
        strcmp(result.values[0], "EXAMPLE+event") != 0 ||
        result.kinds[1] != SHUTTLE_CONSENT_SUBMITTED ||
        strcmp(result.values[1], "{\"name\":\"\xe4\xb8\xad&%\"}") != 0) return 56;

    shuttle_show_consent("<html>test</html>", "{}", record_consent, &result);
    SendMessageW(window, WM_CLOSE, 0, 0);
    CoUninitialize();
    return result.count == 3 && result.kinds[2] == SHUTTLE_CONSENT_CLOSED ? 0 : 57;
}

int main(int argc, char **argv)
{
    int status = make_test_window();
    if (status) return status;
    if (argc != 2) return 3;
    if (strcmp(argv[1], "text") == 0) status = test_text();
    else if (strcmp(argv[1], "keys") == 0) status = test_keys();
    else if (strcmp(argv[1], "battle") == 0) status = test_battle_keys();
    else if (strcmp(argv[1], "enter") == 0) status = test_enter_at_pointer();
    else if (strcmp(argv[1], "touch") == 0) status = test_touch_and_focus();
    else if (strcmp(argv[1], "lifecycle") == 0) status = test_startup_and_close();
    else if (strcmp(argv[1], "first-frame") == 0) status = test_first_frame(0);
    else if (strcmp(argv[1], "failed-frame") == 0) status = test_first_frame(1);
    else if (strcmp(argv[1], "close-during-startup") == 0) status = test_close_during_startup();
    else if (strcmp(argv[1], "consent") == 0) status = test_consent();
    else if (strcmp(argv[1], "maximize") == 0) status = test_maximize_and_stretched_coordinates();
    else return 4;
    if (IsWindow(window)) DestroyWindow(window);
    return status;
}
'''

FAKE_CONSENT = r'''
#include <windows.h>
#include <string.h>

typedef void (CALLBACK *event_fn)(void *, const char *, HRESULT);
static event_fn emit;
static void *context;

__declspec(dllexport) HRESULT WINAPI shuttle_consent_open(
    HWND parent, const char *html, const char *config, event_fn callback,
    void *opaque, void **out)
{
    if (!parent || strcmp(html, "<html>test</html>") || strcmp(config, "{}"))
        return E_INVALIDARG;
    emit = callback;
    context = opaque;
    *out = &context;
    return S_OK;
}

__declspec(dllexport) void WINAPI shuttle_consent_resize(void *form) { (void)form; }
__declspec(dllexport) void WINAPI shuttle_consent_close(void *form)
{
    (void)form;
    emit = NULL;
}

__declspec(dllexport) void WINAPI test_emit(const char *uri)
{
    if (emit) emit(context, uri, S_OK);
}
'''


class WindowInputTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        if not CLANG.is_file():
            raise unittest.SkipTest(f"bundled MinGW clang is unavailable: {CLANG}")
        cls.temp = tempfile.TemporaryDirectory(prefix="shuttle-window-input-")
        cls.exe = Path(cls.temp.name) / "window-input-test.exe"
        source = Path(cls.temp.name) / "window-input-test.c"
        source.write_text(HARNESS, encoding="utf-8")
        fake = Path(cls.temp.name) / "test-consent.c"
        fake.write_text(FAKE_CONSENT, encoding="utf-8")
        dll = Path(cls.temp.name) / "shuttle-consent.dll"
        result = subprocess.run(
            [str(CLANG), "-shared", str(fake), "-o", str(dll)],
            cwd=ROOT, capture_output=True, text=True
        )
        if result.returncode:
            raise RuntimeError(f"consent test DLL compile failed:\n{result.stdout}{result.stderr}")
        host_headers = UPSTREAM / "win"
        x64_headers = host_headers / "x64"
        game_headers = UPSTREAM / "src" / "translation-layer-next"
        tools_headers = UPSTREAM / "tools"
        compatibility = host_headers / "compat"
        command = [
            str(CLANG), "-std=gnu11", "-D_GNU_SOURCE", "-DTL_WINDOWS=1", "-DTL_WIN_COMPAT_IMPL",
            "-D_WIN32_WINNT=0x0A00", "-DWINVER=0x0A00",
            "-ffunction-sections", "-fdata-sections",
            "-include", str(compatibility / "win-compat.h"),
            "-I", str(compatibility), "-I", str(x64_headers),
            "-I", str(game_headers), "-I", str(tools_headers),
            "-I", str(ROOT), "-Wl,--gc-sections", str(source), str(ROOT / "consent-host.c"),
            "-luser32", "-lgdi32", "-lole32", "-lshell32", "-o", str(cls.exe),
        ]
        result = subprocess.run(command, cwd=ROOT, capture_output=True, text=True)
        if result.returncode:
            raise RuntimeError(f"input harness compile failed:\n{result.stdout}{result.stderr}")

    @classmethod
    def tearDownClass(cls):
        if hasattr(cls, "temp"):
            cls.temp.cleanup()

    def run_harness(self, scenario):
        result = subprocess.run(
            [str(self.exe), scenario], cwd=ROOT, capture_output=True, timeout=10
        )
        self.assertEqual(
            result.returncode, 0, (result.stdout + result.stderr).decode(errors="replace")
        )

    def test_committed_unicode_text_is_forwarded_once(self):
        self.run_harness("text")

    def test_text_keys_and_escape_follow_guest_input_actions(self):
        self.run_harness("keys")

    def test_battle_keys_tap_slots_and_controls_once(self):
        self.run_harness("battle")

    def test_enter_taps_at_pointer_and_ignores_outside_window(self):
        self.run_harness("enter")

    def test_maximize_and_stretched_coordinates(self):
        self.run_harness("maximize")

    def test_capture_loss_cancels_touch_and_focus_updates_lifecycle(self):
        self.run_harness("touch")

    def test_startup_focus_minimize_and_close_notify_guest(self):
        self.run_harness("lifecycle")

    def test_translation_progress_and_input_wait_for_first_swap(self):
        self.run_harness("first-frame")

    def test_renderer_failure_reaches_launcher(self):
        self.run_harness("failed-frame")

    def test_close_waits_until_startup_has_released_the_window(self):
        self.run_harness("close-during-startup")

    def test_consent_worker_request_and_window_callback(self):
        self.run_harness("consent")


if __name__ == "__main__":
    unittest.main()
