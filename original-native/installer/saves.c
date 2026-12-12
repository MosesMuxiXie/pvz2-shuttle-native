/* SPDX-License-Identifier: GPL-3.0-or-later */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <commdlg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>

#include "saves.h"
#include "../save-profile.h"
#include "../windows-icon.h"

#define SAVE_DIRECTORY L"game-data\\sdcard\\Android\\data\\com.ea.game.pvz2_shu\\files\\No_Backup"
#define ACTIVE_SAVE SAVE_DIRECTORY L"\\pp.dat"
#define PREVIOUS_SAVE SAVE_DIRECTORY L"\\pp.before-import.dat"
#define MAX_SAVE_PATH 32768

struct save_file {
    unsigned char *bytes;
    DWORD size;
};

static DWORD read_save(const wchar_t *path, struct save_file *save)
{
    HANDLE file = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING,
                              FILE_FLAG_SEQUENTIAL_SCAN, NULL);
    if (file == INVALID_HANDLE_VALUE) return GetLastError();
    LARGE_INTEGER size;
    DWORD error = ERROR_SUCCESS;
    if (GetFileType(file) != FILE_TYPE_DISK)
        error = ERROR_BAD_FORMAT;
    else if (!GetFileSizeEx(file, &size))
        error = GetLastError();
    else if (size.QuadPart <= 0 || size.QuadPart > SHUTTLE_MAX_SAVE_SIZE)
        error = ERROR_BAD_FORMAT;
    else {
        save->bytes = malloc((size_t)size.QuadPart);
        if (!save->bytes)
            error = ERROR_NOT_ENOUGH_MEMORY;
        else if (!ReadFile(file, save->bytes, (DWORD)size.QuadPart, &save->size, NULL))
            error = GetLastError();
        else if (save->size != (DWORD)size.QuadPart)
            error = ERROR_HANDLE_EOF;
    }
    CloseHandle(file);
    return error;
}

/* Prepare the complete replacement in the destination directory so the final
   rename stays on one volume. A failed write leaves the destination intact. */
static DWORD stage_save(const wchar_t *path, const struct save_file *save, wchar_t *temporary)
{
    HANDLE file = INVALID_HANDLE_VALUE;
    for (unsigned attempt = 0; attempt < 16; ++attempt) {
        int length = swprintf(temporary, MAX_SAVE_PATH, L"%ls.shuttle-%lu-%u.tmp", path,
                              (unsigned long)GetCurrentProcessId(), attempt);
        if (length < 0 || length >= MAX_SAVE_PATH) return ERROR_FILENAME_EXCED_RANGE;
        file = CreateFileW(temporary, GENERIC_WRITE, 0, NULL, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, NULL);
        if (file != INVALID_HANDLE_VALUE) break;
        DWORD error = GetLastError();
        if (error != ERROR_FILE_EXISTS || attempt == 15) return error;
    }
    DWORD written;
    DWORD error = ERROR_SUCCESS;
    if (!WriteFile(file, save->bytes, save->size, &written, NULL))
        error = GetLastError();
    else if (written != save->size)
        error = ERROR_WRITE_FAULT;
    else if (!FlushFileBuffers(file))
        error = GetLastError();
    CloseHandle(file);
    if (error) DeleteFileW(temporary);
    return error;
}

static DWORD publish_save(const wchar_t *temporary, const wchar_t *path)
{
    return MoveFileExW(temporary, path, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)
        ? ERROR_SUCCESS : GetLastError();
}

static DWORD write_save(const wchar_t *path, const struct save_file *save)
{
    wchar_t temporary[MAX_SAVE_PATH];
    DWORD error = stage_save(path, save, temporary);
    if (error) return error;
    error = publish_save(temporary, path);
    if (error) DeleteFileW(temporary);
    return error;
}

static DWORD prepare_save_directory(void)
{
    wchar_t directory[] = SAVE_DIRECTORY;
    for (wchar_t *separator = directory;; ++separator) {
        if (*separator != L'\\' && *separator != L'\0') continue;
        wchar_t original = *separator;
        *separator = L'\0';
        if (!CreateDirectoryW(directory, NULL)) {
            DWORD error = GetLastError();
            if (error != ERROR_ALREADY_EXISTS) return error;
            DWORD attributes = GetFileAttributesW(directory);
            if (attributes == INVALID_FILE_ATTRIBUTES) return GetLastError();
            if (!(attributes & FILE_ATTRIBUTE_DIRECTORY)) return ERROR_DIRECTORY;
        }
        if (!original) return ERROR_SUCCESS;
        *separator = original;
    }
}

DWORD import_save(const wchar_t *source)
{
    struct save_file incoming = {0};
    struct save_file current = {0};
    DWORD error = read_save(source, &incoming);
    if (!error && !shuttle_player_save(incoming.bytes, incoming.size)) error = ERROR_BAD_FORMAT;
    if (!error) error = prepare_save_directory();
    wchar_t staged_current[MAX_SAVE_PATH];
    BOOL have_current = FALSE;
    if (!error) {
        error = read_save(ACTIVE_SAVE, &current);
        if (!error) {
            error = stage_save(PREVIOUS_SAVE, &current, staged_current);
            have_current = !error;
        } else if (error == ERROR_FILE_NOT_FOUND)
            error = ERROR_SUCCESS;
    }
    if (!error) error = write_save(ACTIVE_SAVE, &incoming);
    if (have_current) {
        if (error) {
            DeleteFileW(staged_current);
        } else {
            error = publish_save(staged_current, PREVIOUS_SAVE);
            if (error) {
                /* Roll back with a rename, even when the disk has filled up.
                   If rollback also fails, keep the staged save for recovery. */
                DWORD rollback = publish_save(staged_current, ACTIVE_SAVE);
                if (rollback) error = rollback;
            }
        }
    }
    free(current.bytes);
    free(incoming.bytes);
    return error;
}

DWORD backup_save(const wchar_t *destination)
{
    struct save_file save = {0};
    DWORD error = read_save(ACTIVE_SAVE, &save);
    if (!error) error = write_save(destination, &save);
    free(save.bytes);
    return error;
}

enum { BACKUP_BUTTON = 100, RESTORE_BUTTON };

static BOOL in_chinese(void)
{
    return PRIMARYLANGID(GetUserDefaultUILanguage()) == LANG_CHINESE;
}

static const wchar_t *localized(const wchar_t *english, const wchar_t *chinese)
{
    return in_chinese() ? chinese : english;
}

static const wchar_t *save_title(void)
{
    return localized(L"SHUTTLE Save Management", L"SHUTTLE 存档管理");
}

static void save_dialog_error(HWND owner, BOOL restoring, DWORD error)
{
    const wchar_t *message;
    if (restoring && error == ERROR_BAD_FORMAT)
        message = localized(L"Choose a valid SHUTTLE Android player save or backup.",
                            L"请选择有效的 SHUTTLE 安卓存档或备份。");
    else if (!restoring && (error == ERROR_FILE_NOT_FOUND || error == ERROR_PATH_NOT_FOUND))
        message = localized(L"Could not find a save or backup folder.",
                            L"找不到游戏存档或备份文件夹。");
    else
        message = localized(L"Could not complete the save operation.",
                            L"无法完成存档操作。");
    wchar_t detail[256];
    swprintf(detail, ARRAYSIZE(detail), L"%ls\n\n(%lu)", message, (unsigned long)error);
    MessageBoxW(owner, detail, save_title(), MB_OK | MB_ICONERROR);
}

struct save_manager {
    const wchar_t *directory;
    BOOL launch;
};

static void select_save(HWND owner, BOOL restoring)
{
    struct save_manager *manager = (struct save_manager *)GetWindowLongPtrW(owner, GWLP_USERDATA);
    wchar_t path[MAX_SAVE_PATH] = L"";
    if (!restoring) wcscpy(path, L"pp.dat");
    OPENFILENAMEW dialog = {
        .lStructSize = sizeof(dialog),
        .hwndOwner = owner,
        .lpstrFilter = restoring
            ? localized(L"SHUTTLE saves and backups (*.dat, *.bak)\0*.dat;*.bak\0",
                        L"SHUTTLE 存档与备份 (*.dat, *.bak)\0*.dat;*.bak\0")
            : localized(L"SHUTTLE saves (*.dat)\0*.dat\0", L"SHUTTLE 存档 (*.dat)\0*.dat\0"),
        .lpstrFile = path,
        .nMaxFile = ARRAYSIZE(path),
        .lpstrDefExt = L"dat",
        .lpstrTitle = restoring ? localized(L"Restore an Android save", L"恢复安卓存档")
                               : localized(L"Back up the current save", L"备份当前存档"),
        .Flags = OFN_EXPLORER | OFN_NOCHANGEDIR | OFN_PATHMUSTEXIST |
                 (restoring ? OFN_FILEMUSTEXIST : OFN_OVERWRITEPROMPT | OFN_NOREADONLYRETURN),
    };
    BOOL selected = restoring ? GetOpenFileNameW(&dialog) : GetSaveFileNameW(&dialog);
    DWORD dialog_error = selected ? 0 : CommDlgExtendedError();
    /* The Win32 open dialog can change the process's working directory. */
    if (!SetCurrentDirectoryW(manager->directory)) {
        save_dialog_error(owner, restoring, GetLastError());
        return;
    }
    if (!selected) {
        if (dialog_error) save_dialog_error(owner, restoring, dialog_error);
        return;
    }
    if (restoring && GetFileAttributesW(ACTIVE_SAVE) != INVALID_FILE_ATTRIBUTES &&
        MessageBoxW(owner, localized(
            L"Replace the current save and launch the game? The previous save will be kept as pp.before-import.dat.",
            L"替换当前存档并启动游戏？原存档会保留为 pp.before-import.dat。"),
            save_title(), MB_YESNO | MB_ICONQUESTION | MB_DEFBUTTON2) != IDYES) return;

    DWORD error = restoring ? import_save(path) : backup_save(path);
    if (error) {
        save_dialog_error(owner, restoring, error);
    } else if (restoring) {
        manager->launch = TRUE;
        DestroyWindow(owner);
    } else {
        MessageBoxW(owner, localized(L"Save backed up.", L"存档备份完成。"),
                    save_title(), MB_OK | MB_ICONINFORMATION);
    }
}

static LRESULT CALLBACK save_window(HWND window, UINT message, WPARAM wparam, LPARAM lparam)
{
    if (message == WM_DESTROY) shuttle_clear_window_icon(window);
    if (message == WM_COMMAND) {
        switch (LOWORD(wparam)) {
        case BACKUP_BUTTON: select_save(window, FALSE); return 0;
        case RESTORE_BUTTON: select_save(window, TRUE); return 0;
        case IDCANCEL: DestroyWindow(window); return 0;
        }
    }
    return DefWindowProcW(window, message, wparam, lparam);
}

BOOL manage_saves(const wchar_t *directory)
{
    HINSTANCE instance = GetModuleHandleW(NULL);
    WNDCLASSW style = {
        .lpfnWndProc = save_window,
        .hInstance = instance,
        .hCursor = LoadCursorW(NULL, MAKEINTRESOURCEW(32512)),
        .hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1),
        .lpszClassName = L"ShuttleNativeSaveManager",
    };
    if (!RegisterClassW(&style) && GetLastError() != ERROR_CLASS_ALREADY_EXISTS) {
        save_dialog_error(NULL, FALSE, GetLastError());
        return FALSE;
    }
    HWND window = CreateWindowExW(WS_EX_DLGMODALFRAME | WS_EX_CONTROLPARENT, style.lpszClassName,
                                 save_title(), WS_CAPTION | WS_SYSMENU, CW_USEDEFAULT, CW_USEDEFAULT,
                                 440, 158, NULL, NULL, instance, NULL);
    if (!window) {
        save_dialog_error(NULL, FALSE, GetLastError());
        return FALSE;
    }
    shuttle_set_window_icon(window);
    struct save_manager manager = {.directory = directory};
    SetWindowLongPtrW(window, GWLP_USERDATA, (LONG_PTR)&manager);
    HWND directions = CreateWindowW(L"STATIC", localized(
        L"Back up this game’s progress or restore an Android save or backup.",
        L"备份本机游戏进度，或恢复安卓存档或备份。"),
        WS_CHILD | WS_VISIBLE, 16, 16, 390, 35, window, NULL, instance, NULL);
    const struct {
        int id, x, width;
        const wchar_t *text;
    } buttons[] = {
        {BACKUP_BUTTON, 16, 132, localized(L"&Back Up Save", L"备份存档(&B)")},
        {RESTORE_BUTTON, 156, 132, localized(L"&Restore Save", L"恢复存档(&R)")},
        {IDCANCEL, 296, 96, localized(L"&Close", L"关闭(&C)")},
    };
    WPARAM font = (WPARAM)GetStockObject(DEFAULT_GUI_FONT);
    SendMessageW(directions, WM_SETFONT, font, FALSE);
    HWND first = NULL;
    for (size_t i = 0; i < ARRAYSIZE(buttons); ++i) {
        HWND button = CreateWindowW(L"BUTTON", buttons[i].text,
                                    WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON,
                                    buttons[i].x, 60, buttons[i].width, 30, window,
                                    (HMENU)(INT_PTR)buttons[i].id, instance, NULL);
        SendMessageW(button, WM_SETFONT, font, FALSE);
        if (!i) first = button;
    }
    ShowWindow(window, SW_SHOW);
    SetFocus(first);
    MSG message;
    while (IsWindow(window) && GetMessageW(&message, NULL, 0, 0) > 0) {
        if (!IsDialogMessageW(window, &message)) {
            TranslateMessage(&message);
            DispatchMessageW(&message);
        }
    }
    return manager.launch;
}
