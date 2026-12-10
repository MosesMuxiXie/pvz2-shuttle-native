/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef SHUTTLE_INSTALLER_SAVES_H
#define SHUTTLE_INSTALLER_SAVES_H

#include <windows.h>

/* The active and previous saves are relative to the installation directory. */
DWORD import_save(const wchar_t *source);
DWORD backup_save(const wchar_t *destination);
BOOL manage_saves(const wchar_t *directory);

#endif
