/* SPDX-License-Identifier: GPL-2.0-or-later */
#include <windows.h>
#include <wchar.h>
#include "../installer/diagnostics.h"

int wmain(int argc, wchar_t **argv)
{
    if (argc != 2 || !SetEnvironmentVariableW(L"LOCALAPPDATA", argv[1])) return 2;
    WCHAR startup[MAX_PATH], launcher[MAX_PATH];
    if (!shuttle_diagnostic_log_path(startup, ARRAYSIZE(startup), L"shuttle-startup.log") ||
        !shuttle_diagnostic_log_path(launcher, ARRAYSIZE(launcher), L"shuttle-launcher.log")) return 3;
    HANDLE startup_file = CreateFileW(startup, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (startup_file == INVALID_HANDLE_VALUE) return 4;
    CloseHandle(startup_file);
    HANDLE launcher_file = CreateFileW(launcher, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (launcher_file == INVALID_HANDLE_VALUE) return 5;
    CloseHandle(launcher_file);
    if (wcsstr(startup, argv[1]) != startup || wcsstr(launcher, argv[1]) != launcher) return 6;
    if (GetFileAttributesW(startup) == INVALID_FILE_ATTRIBUTES ||
        GetFileAttributesW(launcher) == INVALID_FILE_ATTRIBUTES) return 7;
    return 0;
}
