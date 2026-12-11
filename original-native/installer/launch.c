/* SPDX-License-Identifier: GPL-3.0-or-later */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <shellapi.h>
#include <stdio.h>
#include <wchar.h>

#include "saves.h"
#include "settings.h"

#ifdef SHUTTLE_DEVELOPMENT_BUILD
#define APP_TITLE L"PvZ 2 SHUTTLE Original Native (Development)"
#else
#define APP_TITLE L"PvZ 2 SHUTTLE Original Native"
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

static int start_game(const wchar_t *directory)
{
    DWORD settings_error = shuttle_graphics_settings(SETTINGS_APPLY);
    if (settings_error) return show_error(L"Could not apply game graphics settings.", settings_error);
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

    SECURITY_ATTRIBUTES inherit = { .nLength = sizeof(inherit), .bInheritHandle = TRUE };
    HANDLE log = CreateFileW(L"shuttle-startup.log", GENERIC_WRITE, FILE_SHARE_READ,
                             &inherit, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (log == INVALID_HANDLE_VALUE)
        return show_error(L"Could not write shuttle-startup.log in the installation directory.",
                          GetLastError());
    HANDLE input = CreateFileW(L"NUL", GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE,
                               &inherit, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    if (input == INVALID_HANDLE_VALUE) {
        DWORD error = GetLastError();
        CloseHandle(log);
        return show_error(L"Could not prepare the game process.", error);
    }
    STARTUPINFOW startup = { .cb = sizeof(startup), .dwFlags = STARTF_USESTDHANDLES,
                             .hStdInput = input, .hStdOutput = log, .hStdError = log };
    PROCESS_INFORMATION process;
    BOOL started = CreateProcessW(host, args, NULL, NULL, TRUE, CREATE_NO_WINDOW,
                                  NULL, NULL, &startup, &process);
    DWORD start_error = GetLastError();
    CloseHandle(input);
    CloseHandle(log);
    if (!started) return show_error(L"Could not start shuttle-window.exe.", start_error);

    /* The Android home screen starts each new launch with high resolution checked. */
    settings_error = shuttle_graphics_settings(SETTINGS_CONSUME);
    CloseHandle(process.hThread);
    WaitForSingleObject(process.hProcess, INFINITE);
    DWORD exit_code = 1;
    GetExitCodeProcess(process.hProcess, &exit_code);
    CloseHandle(process.hProcess);
    if (exit_code)
        return show_error(L"The game host stopped. See shuttle-startup.log in the installation directory.", exit_code);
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

static int run_launcher(int argc, wchar_t **argv)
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
        result = run_launcher(argc, argv);
    }
    if (mutex) CloseHandle(mutex);
    LocalFree(argv);
    return result;
}
