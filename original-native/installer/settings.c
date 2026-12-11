/* SPDX-License-Identifier: GPL-3.0-or-later */
#define WIN32_LEAN_AND_MEAN
#include "settings.h"
#include "../windows-icon.h"
#include <wchar.h>

struct graphics_settings {
    wchar_t path[32768];
    BOOL high;
};

static INT_PTR CALLBACK graphics_dialog(HWND window, UINT msg, WPARAM wp, LPARAM lp)
{
    if (msg == WM_INITDIALOG) {
        struct graphics_settings *settings = (struct graphics_settings *)lp;
        SetWindowLongPtrW(window, DWLP_USER, lp);
        shuttle_set_window_icon(window);
        if (PRIMARYLANGID(GetUserDefaultUILanguage()) == LANG_CHINESE) {
            SetWindowTextW(window, L"SHUTTLE 设置");
            SetDlgItemTextW(window, SHUTTLE_HIGH_QUALITY, L"高画质（下次启动）");
            SetDlgItemTextW(window, IDOK, L"确定");
            SetDlgItemTextW(window, IDCANCEL, L"取消");
        }
        CheckDlgButton(window, SHUTTLE_HIGH_QUALITY, settings->high ? BST_CHECKED : BST_UNCHECKED);
        return TRUE;
    }
    if (msg == WM_COMMAND && LOWORD(wp) == IDOK) {
        struct graphics_settings *settings = (struct graphics_settings *)GetWindowLongPtrW(window, DWLP_USER);
        settings->high = IsDlgButtonChecked(window, SHUTTLE_HIGH_QUALITY) == BST_CHECKED;
        EndDialog(window, IDOK);
        return TRUE;
    }
    if ((msg == WM_COMMAND && LOWORD(wp) == IDCANCEL) || msg == WM_CLOSE) {
        EndDialog(window, IDCANCEL);
        return TRUE;
    }
    if (msg == WM_DESTROY) shuttle_clear_window_icon(window);
    return FALSE;
}

/* Called after the launcher has set its working directory to the installation. */
DWORD shuttle_graphics_settings(enum shuttle_settings_action action)
{
    struct graphics_settings settings;
    DWORD len = GetFullPathNameW(L"game-data\\config\\launcher.ini",
                                 ARRAYSIZE(settings.path), settings.path, NULL);
    if (!len) return GetLastError();
    if (len >= ARRAYSIZE(settings.path)) return ERROR_FILENAME_EXCED_RANGE;
    wchar_t value[16];
    GetPrivateProfileStringW(L"Graphics", L"HighResolution", L"", value, ARRAYSIZE(value), settings.path);
    BOOL saved = !wcscmp(value, L"0") || !wcscmp(value, L"1");
    if (action == SETTINGS_CONSUME) {
        if (saved && !WritePrivateProfileStringW(L"Graphics", L"HighResolution", NULL, settings.path))
            return GetLastError();
        return ERROR_SUCCESS;
    }
    if (action == SETTINGS_APPLY) {
        if (saved && !SetEnvironmentVariableW(L"SHUTTLE_HIGH_RESOLUTION", value)) return GetLastError();
        return ERROR_SUCCESS;
    }
    if (!saved) {
        DWORD size = GetEnvironmentVariableW(L"SHUTTLE_HIGH_RESOLUTION", value, ARRAYSIZE(value));
        if (size != 1) value[0] = L'\0';
    }
    settings.high = wcscmp(value, L"0") != 0;
    INT_PTR choice = DialogBoxParamW(GetModuleHandleW(NULL), MAKEINTRESOURCEW(SHUTTLE_SETTINGS_DIALOG),
                                     NULL, graphics_dialog, (LPARAM)&settings);
    if (choice == -1) return GetLastError();
    if (choice != IDOK) return ERROR_SUCCESS;
    if (!CreateDirectoryW(L"game-data", NULL) && GetLastError() != ERROR_ALREADY_EXISTS) return GetLastError();
    if (!CreateDirectoryW(L"game-data\\config", NULL) && GetLastError() != ERROR_ALREADY_EXISTS) return GetLastError();
    if (!WritePrivateProfileStringW(L"Graphics", L"HighResolution",
                                    settings.high ? L"1" : L"0", settings.path)) return GetLastError();
    return ERROR_SUCCESS;
}
