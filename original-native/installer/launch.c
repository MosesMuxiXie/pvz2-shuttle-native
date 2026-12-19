/* SPDX-License-Identifier: GPL-3.0-or-later */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <shellapi.h>
#include <stdio.h>
#include <stdarg.h>
#include <stdint.h>
#include <string.h>
#include <wchar.h>

#include "saves.h"
#include "settings.h"
#include "diagnostics.h"
#include "update-path.h"

#ifdef SHUTTLE_DEVELOPMENT_BUILD
#define APP_TITLE L"PvZ 2 SHUTTLE Original Native (Development)"
#else
#define APP_TITLE L"PvZ 2 SHUTTLE Original Native"
#endif
#ifndef SHUTTLE_RELEASE_TAG
#define SHUTTLE_RELEASE_TAG L"original-native-26.11.1-t3"
#endif
#ifdef SHUTTLE_BUNDLED_GAME_DATA
#define BUNDLED_GAME_DATA 1
#else
#define BUNDLED_GAME_DATA 0
#endif
#ifndef APP_MUTEX
#define APP_MUTEX L"Local\\ShuttleOriginalNative26-40EF8BB9-694E-4481-B9D3-2C0F983AEDE8"
#endif

static int show_error(const wchar_t *message, DWORD error)
{
    wchar_t detail[512];
    swprintf(detail, ARRAYSIZE(detail), L"%ls\n\nCode %lu.", message, (unsigned long)error);
    MessageBoxW(NULL, detail, APP_TITLE, MB_OK | MB_ICONERROR);
    return 1;
}

static void report(HANDLE log, const char *format, ...)
{
    char line[512];
    va_list args;
    va_start(args, format);
    int count = vsnprintf(line, sizeof line, format, args);
    va_end(args);
    if (count < 0) {
        const char *fallback = "LOG-001: diagnostic formatting failed\r\n";
        DWORD written = 0;
        WriteFile(log, fallback, (DWORD)strlen(fallback), &written, NULL);
        OutputDebugStringA(fallback);
        return;
    }
    DWORD length = (DWORD)((size_t)count < sizeof line ? count : sizeof line - 1);
    DWORD offset = 0;
    while (offset < length) {
        DWORD written = 0;
        if (!WriteFile(log, line + offset, length - offset, &written, NULL) || !written) {
            OutputDebugStringA("LOG-001: diagnostic write failed\r\n");
            break;
        }
        offset += written;
    }
    if ((size_t)count >= sizeof line) {
        const char *truncated = " [truncated]\r\n";
        DWORD written = 0;
        WriteFile(log, truncated, (DWORD)strlen(truncated), &written, NULL);
    }
}

static void report_stage(HANDLE log, const char *stage, const char *status)
{
    report(log, "stage=%s status=%s\r\n", stage, status);
}

static HANDLE open_report(SECURITY_ATTRIBUTES *inherit, wchar_t *directory, DWORD directory_capacity,
                          const wchar_t **path)
{
    static wchar_t primary[MAX_PATH], previous[MAX_PATH], fallback[MAX_PATH];
    BOOL have_directory = shuttle_diagnostic_log_directory(directory, directory_capacity);
    if (have_directory &&
        (!shuttle_diagnostic_log_path(primary, ARRAYSIZE(primary), L"shuttle-startup.log") ||
         !shuttle_diagnostic_log_path(previous, ARRAYSIZE(previous), L"shuttle-startup.previous.log")))
        have_directory = FALSE;
    *path = have_directory ? primary : L"shuttle-startup.log";
    BOOL rotated = MoveFileExW(*path, have_directory ? previous : L"shuttle-startup.previous.log",
                               MOVEFILE_REPLACE_EXISTING);
    HANDLE log = INVALID_HANDLE_VALUE;
    if (rotated || GetLastError() == ERROR_FILE_NOT_FOUND)
        log = CreateFileW(*path, GENERIC_WRITE, FILE_SHARE_READ, inherit, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, NULL);
    if (log == INVALID_HANDLE_VALUE) {
        if (have_directory && shuttle_diagnostic_log_path(fallback, ARRAYSIZE(fallback), L"shuttle-startup.fallback.log"))
            *path = fallback;
        else
            *path = L"shuttle-startup.fallback.log";
        log = CreateFileW(*path, GENERIC_WRITE, FILE_SHARE_READ, inherit, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    }
    if (log == INVALID_HANDLE_VALUE) {
        *path = NULL;
        return CreateFileW(L"NUL", GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE,
                           inherit, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    }
    SYSTEMTIME now;
    GetSystemTime(&now);
#if defined(__aarch64__)
    const char *architecture = "arm64";
#else
    const char *architecture = "x64";
#endif
#ifdef SHUTTLE_DEVELOPMENT_BUILD
    const char *edition = "dev";
#else
    const char *edition = "release";
#endif
    report(log, "SHUTTLE diagnostics-1 Windows %s session started %04u-%02u-%02uT%02u:%02u:%02uZ\r\n"
           "release=%ls edition=%s\r\n", architecture, now.wYear, now.wMonth, now.wDay,
           now.wHour, now.wMinute, now.wSecond, SHUTTLE_RELEASE_TAG, edition);
    SYSTEM_INFO system = {0};
    MEMORYSTATUSEX memory = {.dwLength = sizeof(memory)};
    GetNativeSystemInfo(&system);
    GlobalMemoryStatusEx(&memory);
    report(log, "environment=page_size:%lu processors:%lu physical_memory:%lluMiB available_memory:%lluMiB\r\n",
           (unsigned long)system.dwPageSize, (unsigned long)system.dwNumberOfProcessors,
           (unsigned long long)(memory.ullTotalPhys >> 20), (unsigned long long)(memory.ullAvailPhys >> 20));
    return log;
}

static int host_error(const wchar_t *message, DWORD error, const wchar_t *directory, const wchar_t *path)
{
    wchar_t detail[1024];
    if (path && wcschr(path, L':'))
        swprintf(detail, ARRAYSIZE(detail), L"%ls\n\nCode %lu (0x%08lx).\n\nDiagnostic log\n%ls",
                 message, (unsigned long)error, (unsigned long)error, path);
    else if (path && directory && wcslen(directory) < 768)
        swprintf(detail, ARRAYSIZE(detail), L"%ls\n\nCode %lu (0x%08lx).\n\nDiagnostic log\n%ls\\%ls",
                 message, (unsigned long)error, (unsigned long)error, directory, path);
    else
        swprintf(detail, ARRAYSIZE(detail), L"%ls\n\nCode %lu.\n\n%ls", message, (unsigned long)error,
                 path ? path : L"Could not write a diagnostic log in the installation folder.");
    MessageBoxW(NULL, detail, APP_TITLE, MB_OK | MB_ICONERROR);
    return 1;
}

static void apply_low_memory_default(void)
{
    wchar_t configured[16] = {0};
    GetPrivateProfileStringW(L"Graphics", L"HighResolution", L"", configured,
                             ARRAYSIZE(configured), L"game-data\\config\\launcher.ini");
    if (!wcscmp(configured, L"0") || !wcscmp(configured, L"1")) {
        SetEnvironmentVariableW(L"SHUTTLE_QUALITY_SOURCE", L"stored-setting");
        return;
    }
    wchar_t override[8] = {0};
    if (GetEnvironmentVariableW(L"SHUTTLE_HIGH_RESOLUTION", override, ARRAYSIZE(override)) > 0) {
        SetEnvironmentVariableW(L"SHUTTLE_QUALITY_SOURCE", L"environment-override");
        return;
    }
    MEMORYSTATUSEX memory = {.dwLength = sizeof(memory)};
    if (!GlobalMemoryStatusEx(&memory)) {
        SetEnvironmentVariableW(L"SHUTTLE_QUALITY_SOURCE", L"launcher-default-memory-query-failed");
        return;
    }
    if (memory.ullTotalPhys <= (8ull << 30)) {
        if (SetEnvironmentVariableW(L"SHUTTLE_HIGH_RESOLUTION", L"0")) {
            SetEnvironmentVariableW(L"SHUTTLE_QUALITY_SOURCE", L"automatic-low-memory");
            return;
        }
        SetEnvironmentVariableW(L"SHUTTLE_QUALITY_SOURCE", L"launcher-default-environment-write-failed");
        return;
    }
    SetEnvironmentVariableW(L"SHUTTLE_QUALITY_SOURCE", L"launcher-default");
}

static int start_game(const wchar_t *directory)
{
    /* The upstream ZIP and file shims receive ASCII paths. Windows resolves
       them against the Unicode working directory inherited by the child. */
    wchar_t host[32768];
    int written = swprintf(host, ARRAYSIZE(host), L"%ls\\shuttle-window.exe", directory);
    if (written < 0 || (size_t)written >= ARRAYSIZE(host))
        return show_error(L"The installation directory is too long.", ERROR_FILENAME_EXCED_RANGE);
    wchar_t profile[32768];
    written = swprintf(profile, ARRAYSIZE(profile), L"%ls\\game-data\\cache\\consent-webview2", directory);
    if (written < 0 || (size_t)written >= ARRAYSIZE(profile))
        return show_error(L"The installation directory is too long.", ERROR_FILENAME_EXCED_RANGE);
    if (!SetEnvironmentVariableW(L"WEBVIEW2_USER_DATA_FOLDER", profile))
        return show_error(L"Could not set up the game’s WebView2 profile.", GetLastError());
    wchar_t args[] = L"shuttle-window.exe shuttle.apk game-data libEGL.dll libGLESv2.dll";
    SetEnvironmentVariableW(L"TL_X64_OPT", L"0");
    SetEnvironmentVariableW(L"TL_X64_JOBS", L"5");
    SetEnvironmentVariableW(L"SHUTTLE_FRAME_DIR", NULL);
#if defined(SHUTTLE_REQUIRE_AOT)
    if (GetFileAttributesW(L"game-data\\aot\\manifest.json") == INVALID_FILE_ATTRIBUTES)
        return show_error(L"AOT-001: Missing precompiled game components. Repair this installation.", ERROR_FILE_NOT_FOUND);
    SetEnvironmentVariableW(L"SHUTTLE_AOT_DIR", L"game-data\\aot");
    SetEnvironmentVariableW(L"SHUTTLE_AOT_STRICT", L"1");
#else
    SetEnvironmentVariableW(L"SHUTTLE_AOT_DIR", NULL);
    SetEnvironmentVariableW(L"SHUTTLE_AOT_STRICT", NULL);
#endif

    SECURITY_ATTRIBUTES inherit = { .nLength = sizeof(inherit), .bInheritHandle = TRUE };
    wchar_t diagnostic_directory[MAX_PATH] = {0};
    const wchar_t *path;
    HANDLE log = open_report(&inherit, diagnostic_directory, ARRAYSIZE(diagnostic_directory), &path);
    if (log == INVALID_HANDLE_VALUE)
        return show_error(L"Could not prepare game output.", GetLastError());
    SetEnvironmentVariableW(L"SHUTTLE_LOG_DIR", *diagnostic_directory ? diagnostic_directory : directory);
    /* The launcher WebView writes its event log before this per-run log exists. */
    wchar_t launcher_log_path[MAX_PATH];
    if (!shuttle_diagnostic_log_path(launcher_log_path, ARRAYSIZE(launcher_log_path), L"shuttle-launcher.log"))
        swprintf(launcher_log_path, ARRAYSIZE(launcher_log_path), L"%ls\\shuttle-launcher.log", directory);
    HANDLE launcher_log = CreateFileW(launcher_log_path, FILE_APPEND_DATA,
        FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (launcher_log != INVALID_HANDLE_VALUE) {
        static const char marker[] = "event=game-host-launcher-bridge status=connected\r\n";
        DWORD written = 0;
        WriteFile(launcher_log, marker, (DWORD)(sizeof(marker) - 1), &written, NULL);
        CloseHandle(launcher_log);
    }
    if (path) {
        HANDLE launch_log = CreateFileW(path, FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE,
                                        NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
        if (launch_log != INVALID_HANDLE_VALUE) {
            static const char marker[] = "stage=01-launcher status=ok detail=launcher_and_host_logs_separate\r\n";
            DWORD written = 0;
            WriteFile(launch_log, marker, (DWORD)(sizeof(marker) - 1), &written, NULL);
            CloseHandle(launch_log);
        }
    }
    report_stage(log, "01-launcher", "ok");
    ULARGE_INTEGER available = {0}, total = {0}, free_bytes = {0};
    if (GetDiskFreeSpaceExW(directory, &available, &total, &free_bytes))
        report(log, "disk=%lluMiB available=%lluMiB\r\n",
               (unsigned long long)(available.QuadPart >> 20),
               (unsigned long long)(free_bytes.QuadPart >> 20));
    HANDLE input = CreateFileW(L"NUL", GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE,
                               &inherit, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    if (input == INVALID_HANDLE_VALUE) {
        DWORD error = GetLastError();
        report(log, "error=INPUT-001 win32=%lu\r\n", (unsigned long)error);
        report(log, "Could not prepare input: %lu\r\n", (unsigned long)error);
        CloseHandle(log);
        return host_error(L"Could not prepare the game process.", error, directory, path);
    }
    STARTUPINFOW startup = { .cb = sizeof(startup), .dwFlags = STARTF_USESTDHANDLES,
                             .hStdInput = input, .hStdOutput = log, .hStdError = log };
    PROCESS_INFORMATION process;
    BOOL started = CreateProcessW(host, args, NULL, NULL, TRUE, CREATE_NO_WINDOW,
                                  NULL, NULL, &startup, &process);
    DWORD start_error = GetLastError();
    CloseHandle(input);
    if (!started) {
        report(log, "error=CORE-001 win32=%lu\r\n", (unsigned long)start_error);
        report(log, "CreateProcess failed: %lu\r\n", (unsigned long)start_error);
        CloseHandle(log);
        return host_error(L"Could not start shuttle-window.exe.", start_error, directory, path);
    }

    /* The Android home screen starts each new launch with high resolution checked. */
    DWORD settings_error = shuttle_graphics_settings(SETTINGS_CONSUME);
    report_stage(log, "02-host-process", "ok");
    CloseHandle(process.hThread);
    WaitForSingleObject(process.hProcess, INFINITE);
    DWORD exit_code = 1;
    GetExitCodeProcess(process.hProcess, &exit_code);
    CloseHandle(process.hProcess);
    report(log, "host exit code: %lu (0x%08lx)\r\n", (unsigned long)exit_code, (unsigned long)exit_code);
    report_stage(log, "host-exit", exit_code ? "failed" : "ok");
    FlushFileBuffers(log);
    CloseHandle(log);
    if (exit_code)
        return host_error(L"The game host stopped.", exit_code, directory, path);
    if (settings_error)
        return show_error(L"Could not reset graphics settings for the next launch.", settings_error);
    return 0;
}

enum action { START_GAME, SETTINGS, MANAGE_SAVES, IMPORT_SAVE, BACKUP_SAVE };

static int save_command_error(const wchar_t *command, DWORD error)
{
    fwprintf(stderr, L"%ls failed (Windows error %lu).\n", command, (unsigned long)error);
    return 1;
}

typedef int (__cdecl *show_launcher_fn)(const wchar_t *, int, int, int *, int *,
                                      wchar_t *, size_t, void (__cdecl *)(void));

static void __cdecl open_save_manager(void)
{
    wchar_t directory[32768];
    DWORD length = GetCurrentDirectoryW(ARRAYSIZE(directory), directory);
    if (length && length < ARRAYSIZE(directory)) (void)manage_saves(directory);
}

static BOOL file_exists(const wchar_t *path)
{
    const DWORD flags = GetFileAttributesW(path);
    return flags != INVALID_FILE_ATTRIBUTES && !(flags & FILE_ATTRIBUTE_DIRECTORY);
}

static void cleanup_completed_updates(void)
{
    wchar_t dir[MAX_PATH], path[MAX_PATH];
    if (!shuttle_update_directory(dir, ARRAYSIZE(dir), FALSE) ||
        wcslen(dir) + 1 + 8 + 64 + 4 >= ARRAYSIZE(path)) return;
    swprintf(path, ARRAYSIZE(path), L"%ls\\Shuttle-*.exe", dir);
    WIN32_FIND_DATAW entry;
    HANDLE search = FindFirstFileW(path, &entry);
    if (search == INVALID_HANDLE_VALUE) return;
    do {
        const wchar_t *name = entry.cFileName;
        if ((entry.dwFileAttributes & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT)) ||
            wcsncmp(name, L"Shuttle-", 8) || wcsspn(name + 8, L"0123456789abcdef") != 64 ||
            wcscmp(name + 72, L".exe")) continue;
        swprintf(path, ARRAYSIZE(path), L"%ls\\%ls", dir, name);
        /* A running setup may still hold the file. Retry on the next launch. */
        DeleteFileW(path);
    } while (FindNextFileW(search, &entry));
    FindClose(search);
}

static int run_launcher(int argc, wchar_t **argv, wchar_t *update_path, size_t path_capacity)
{
    enum action action = START_GAME;
    if (argc == 2 && !wcscmp(argv[1], L"--manage-saves"))
        action = MANAGE_SAVES;
    else if (argc == 2 && !wcscmp(argv[1], L"--settings"))
        action = SETTINGS;
    else if (argc == 3 && !wcscmp(argv[1], L"--import-save"))
        action = IMPORT_SAVE;
    else if (argc == 3 && !wcscmp(argv[1], L"--backup-save"))
        action = BACKUP_SAVE;
    else if (argc != 1) {
        fputws(L"Usage: ShuttleNative.exe [--settings | --manage-saves | --import-save PATH | --backup-save PATH]\n",
               stderr);
        return 1;
    }

    wchar_t save_path[32768];
    if (action == IMPORT_SAVE || action == BACKUP_SAVE) {
        if (!argv[2][0]) return save_command_error(argv[1], ERROR_INVALID_NAME);
        DWORD length = GetFullPathNameW(argv[2], ARRAYSIZE(save_path), save_path, NULL);
        if (!length) return save_command_error(argv[1], GetLastError());
        if (length >= ARRAYSIZE(save_path))
            return save_command_error(argv[1], ERROR_FILENAME_EXCED_RANGE);
    }
    wchar_t directory[32768];
    DWORD length = GetModuleFileNameW(NULL, directory, ARRAYSIZE(directory));
    if (!length || length >= ARRAYSIZE(directory))
        return show_error(L"Could not locate the installation directory.", GetLastError());
    wchar_t *separator = wcsrchr(directory, L'\\');
    if (!separator) return show_error(L"Could not locate the installation directory.", ERROR_BAD_PATHNAME);
    *separator = L'\0';
    if (!SetCurrentDirectoryW(directory))
        return show_error(L"Could not open the installation directory.", GetLastError());

    if (action == SETTINGS) {
        DWORD error = shuttle_graphics_settings(SETTINGS_EDIT);
        return error ? show_error(L"Could not save game graphics settings.", error) : 0;
    }
    if (action == MANAGE_SAVES && !manage_saves(directory)) return 0;
    if (action == IMPORT_SAVE) {
        DWORD error = import_save(save_path);
        if (error) return save_command_error(argv[1], error);
    }
    if (action == BACKUP_SAVE) {
        DWORD error = backup_save(save_path);
        return error ? save_command_error(argv[1], error) : 0;
    }
    DWORD error = shuttle_graphics_settings(SETTINGS_APPLY);
    if (error) return show_error(L"Could not apply game graphics settings.", error);
    if (action == START_GAME) {
        cleanup_completed_updates();
        apply_low_memory_default();
        /* Keep the DLL loaded for any in-flight background operations. */
        HMODULE dll = LoadLibraryExW(L"shuttle-consent.dll", NULL,
                                    LOAD_LIBRARY_SEARCH_APPLICATION_DIR | LOAD_LIBRARY_SEARCH_SYSTEM32);
        FARPROC entry = dll ? GetProcAddress(dll, "shuttle_launcher") : NULL;
        if (!entry) return show_error(L"Could not open the SHUTTLE launcher. Reinstall the game.", GetLastError());
        show_launcher_fn show_launcher = (show_launcher_fn)(void *)entry;
        wchar_t quality[2] = {0};
        int high = GetEnvironmentVariableW(L"SHUTTLE_HIGH_RESOLUTION", quality, ARRAYSIZE(quality)) != 1 || quality[0] != L'0';
        int fps = 0;
        const BOOL ready = file_exists(L"shuttle.apk") && file_exists(
            L"game-data\\sdcard\\Android\\obb\\com.ea.game.pvz2_shu\\main.460.com.ea.game.pvz2_shu.obb");
        const int choice = show_launcher(SHUTTLE_RELEASE_TAG, ready, BUNDLED_GAME_DATA, &high, &fps,
                                         update_path, path_capacity, open_save_manager);
        if (choice == 0 || choice == 2) return 0;
        if (choice != 1) return show_error(L"Could not open the SHUTTLE launcher.", ERROR_OPEN_FAILED);
        if (!SetEnvironmentVariableW(L"SHUTTLE_HIGH_RESOLUTION", high ? L"1" : L"0") ||
            !SetEnvironmentVariableW(L"SHUTTLE_FPS_LIMIT", fps == 30 ? L"30" : fps == 60 ? L"60" : L"0"))
            return show_error(L"Could not apply game graphics settings.", GetLastError());
    }
    return start_game(directory);
}

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE previous, PWSTR command_line, int show)
{
    (void)instance;
    (void)previous;
    (void)command_line;
    (void)show;

    int argc;
    wchar_t **argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    if (!argv) return show_error(L"Could not read the launcher arguments.", GetLastError());

    HANDLE mutex = CreateMutexW(NULL, FALSE, APP_MUTEX);
    DWORD mutex_status = GetLastError();
    int result;
    wchar_t update_path[1024] = {0};
    if (!mutex) {
        result = show_error(L"Could not start the launcher.", mutex_status);
    } else if (mutex_status == ERROR_ALREADY_EXISTS) {
        if (argc > 1 && (!wcscmp(argv[1], L"--import-save") || !wcscmp(argv[1], L"--backup-save")))
            result = save_command_error(argv[1], ERROR_BUSY);
        else {
            MessageBoxW(NULL, L"Close the game and any Save Management windows before opening another.",
                        APP_TITLE, MB_OK);
            result = 0;
        }
    } else {
        result = run_launcher(argc, argv, update_path, ARRAYSIZE(update_path));
    }
    if (mutex) CloseHandle(mutex);
    LocalFree(argv);
    if (*update_path) {
        /* Setup replaces this very executable. Waiting for it here keeps the
           launcher and its DLL mapped throughout the upgrade. */
        wchar_t log_path[MAX_PATH], parameters[MAX_PATH + 16];
        const BOOL have_log = shuttle_diagnostic_log_path(log_path, ARRAYSIZE(log_path), L"shuttle-setup.log");
        if (have_log) swprintf(parameters, ARRAYSIZE(parameters), L"/LOG=\"%ls\"", log_path);
        SHELLEXECUTEINFOW setup = {.cbSize = sizeof(setup), .fMask = SEE_MASK_NOASYNC,
                                   .lpVerb = L"open", .lpFile = update_path, .nShow = SW_SHOWNORMAL,
                                   .lpParameters = have_log ? parameters : NULL};
        if (!ShellExecuteExW(&setup)) {
            const DWORD error = GetLastError();
            DeleteFileW(update_path);
            return show_error(L"Could not open the verified installer.", error);
        }
    }
    return result;
}
