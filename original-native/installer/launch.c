/* SPDX-License-Identifier: GPL-3.0-or-later */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>
#include <wchar.h>

#define APP_TITLE L"PvZ 2 SHUTTLE Original Native (Development)"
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

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE previous, PWSTR command_line, int show)
{
    (void)instance;
    (void)previous;
    (void)command_line;
    (void)show;

    HANDLE mutex = CreateMutexW(NULL, FALSE, APP_MUTEX);
    DWORD mutex_status = GetLastError();
    if (!mutex) return show_error(L"Could not start the launcher.", mutex_status);
    if (mutex_status == ERROR_ALREADY_EXISTS) {
        CloseHandle(mutex);
        MessageBoxW(NULL, L"The development build is already running.", APP_TITLE, MB_OK);
        return 0;
    }

    wchar_t directory[32768];
    DWORD length = GetModuleFileNameW(NULL, directory, ARRAYSIZE(directory));
    if (!length || length >= ARRAYSIZE(directory)) {
        DWORD error = GetLastError();
        CloseHandle(mutex);
        return show_error(L"Could not locate the installation directory.", error);
    }
    *wcsrchr(directory, L'\\') = L'\0';
    if (!SetCurrentDirectoryW(directory)) {
        DWORD error = GetLastError();
        CloseHandle(mutex);
        return show_error(L"Could not open the installation directory.", error);
    }

    /* The upstream ZIP and file shims receive ASCII paths. Windows resolves
       them against the Unicode working directory inherited by the child. */
    wchar_t host[32768];
    int written = swprintf(host, ARRAYSIZE(host), L"%ls\\shuttle-window.exe", directory);
    if (written < 0 || (size_t)written >= ARRAYSIZE(host)) {
        CloseHandle(mutex);
        return show_error(L"The installation directory is too long.", ERROR_FILENAME_EXCED_RANGE);
    }
    wchar_t profile[32768];
    written = swprintf(profile, ARRAYSIZE(profile), L"%ls\\game-data\\cache\\consent-webview2", directory);
    if (written < 0 || (size_t)written >= ARRAYSIZE(profile)) {
        CloseHandle(mutex);
        return show_error(L"The installation directory is too long.", ERROR_FILENAME_EXCED_RANGE);
    }
    if (!SetEnvironmentVariableW(L"WEBVIEW2_USER_DATA_FOLDER", profile)) {
        DWORD error = GetLastError();
        CloseHandle(mutex);
        return show_error(L"Could not set up the game’s WebView2 profile.", error);
    }
    wchar_t args[] = L"shuttle-window.exe shuttle.apk game-data libEGL.dll libGLESv2.dll";
    SetEnvironmentVariableW(L"TL_X64_OPT", L"0");
    SetEnvironmentVariableW(L"TL_X64_JOBS", L"5");
    SetEnvironmentVariableW(L"SHUTTLE_FRAME_DIR", NULL);

    SECURITY_ATTRIBUTES inherit = { .nLength = sizeof(inherit), .bInheritHandle = TRUE };
    HANDLE log = CreateFileW(L"shuttle-startup.log", GENERIC_WRITE, FILE_SHARE_READ,
                             &inherit, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (log == INVALID_HANDLE_VALUE) {
        DWORD error = GetLastError();
        CloseHandle(mutex);
        return show_error(L"Could not write shuttle-startup.log in the installation directory.", error);
    }
    HANDLE input = CreateFileW(L"NUL", GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE,
                               &inherit, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    if (input == INVALID_HANDLE_VALUE) {
        DWORD error = GetLastError();
        CloseHandle(log);
        CloseHandle(mutex);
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
    if (!started) {
        CloseHandle(mutex);
        return show_error(L"Could not start shuttle-window.exe.", start_error);
    }

    CloseHandle(process.hThread);
    WaitForSingleObject(process.hProcess, INFINITE);
    DWORD exit_code = 1;
    GetExitCodeProcess(process.hProcess, &exit_code);
    CloseHandle(process.hProcess);
    CloseHandle(mutex);
    if (exit_code)
        return show_error(L"The game host stopped. See shuttle-startup.log in the installation directory.", exit_code);
    return 0;
}
