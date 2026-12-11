/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef SHUTTLE_WINDOWS_ICON_H
#define SHUTTLE_WINDOWS_ICON_H

#include <windows.h>

#define SHUTTLE_ICON_FILE L"shuttle.ico"

/* The launcher and host both use the installation as their working directory. */
static inline void shuttle_set_window_icon(HWND window)
{
    HICON large = (HICON)LoadImageW(NULL, SHUTTLE_ICON_FILE, IMAGE_ICON,
        GetSystemMetrics(SM_CXICON), GetSystemMetrics(SM_CYICON), LR_LOADFROMFILE);
    HICON small = (HICON)LoadImageW(NULL, SHUTTLE_ICON_FILE, IMAGE_ICON,
        GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON), LR_LOADFROMFILE);
    if (large) SendMessageW(window, WM_SETICON, ICON_BIG, (LPARAM)large);
    if (small) SendMessageW(window, WM_SETICON, ICON_SMALL, (LPARAM)small);
}

/* Called before the window is destroyed to release the file-backed handles. */
static inline void shuttle_clear_window_icon(HWND window)
{
    HICON large = (HICON)SendMessageW(window, WM_SETICON, ICON_BIG, 0);
    HICON small = (HICON)SendMessageW(window, WM_SETICON, ICON_SMALL, 0);
    if (large) DestroyIcon(large);
    if (small) DestroyIcon(small);
}

int shuttle_write_app_icon(void);

#endif
