/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef SHUTTLE_DIAGNOSTICS_H
#define SHUTTLE_DIAGNOSTICS_H

#include <windows.h>
#include <wchar.h>
#include <string.h>

static BOOL shuttle_diagnostic_append(WCHAR *value, DWORD capacity, const WCHAR *suffix)
{
    size_t length = wcslen(value);
    size_t suffix_length = wcslen(suffix);
    if (length + suffix_length + 1 > capacity) return FALSE;
    memcpy(value + length, suffix, (suffix_length + 1) * sizeof(*value));
    return TRUE;
}

static BOOL shuttle_diagnostic_log_directory(WCHAR *directory, DWORD capacity)
{
    DWORD length = GetEnvironmentVariableW(L"LOCALAPPDATA", directory, capacity);
    if (!length || length >= capacity) {
        length = GetTempPathW(capacity, directory);
        if (!length || length >= capacity) return FALSE;
    }
    if (!shuttle_diagnostic_append(directory, capacity, L"\\PvZ2SHUTTLE")) return FALSE;
    if (!CreateDirectoryW(directory, NULL) && GetLastError() != ERROR_ALREADY_EXISTS) return FALSE;
    if (!shuttle_diagnostic_append(directory, capacity, L"\\OriginalNative")) return FALSE;
    if (!CreateDirectoryW(directory, NULL) && GetLastError() != ERROR_ALREADY_EXISTS) return FALSE;
    const DWORD attributes = GetFileAttributesW(directory);
    return attributes != INVALID_FILE_ATTRIBUTES && (attributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
}

static BOOL shuttle_diagnostic_log_path(WCHAR *path, DWORD capacity, const WCHAR *name)
{
    if (!capacity || !shuttle_diagnostic_log_directory(path, capacity) ||
        !shuttle_diagnostic_append(path, capacity, L"\\") ||
        !shuttle_diagnostic_append(path, capacity, name)) return FALSE;
    return TRUE;
}

#endif
