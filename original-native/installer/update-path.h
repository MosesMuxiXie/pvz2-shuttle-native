/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef SHUTTLE_UPDATE_PATH_H
#define SHUTTLE_UPDATE_PATH_H

#include <windows.h>
#include <wchar.h>

/* Completed downloads only. Partial downloads retain their pre-r10 location. */
static BOOL shuttle_update_directory(wchar_t *path, DWORD capacity, BOOL create)
{
    const wchar_t folder[] = L"PvZ2SHUTTLE-Updates";
    DWORD length = GetTempPathW(capacity, path);
    if (!length || length >= capacity || capacity - length < ARRAYSIZE(folder)) return FALSE;
    memcpy(path + length, folder, sizeof(folder));
    if (create && !CreateDirectoryW(path, NULL) && GetLastError() != ERROR_ALREADY_EXISTS)
        return FALSE;
    DWORD flags = GetFileAttributesW(path);
    return flags != INVALID_FILE_ATTRIBUTES && (flags & FILE_ATTRIBUTE_DIRECTORY) &&
           !(flags & FILE_ATTRIBUTE_REPARSE_POINT);
}

#endif
