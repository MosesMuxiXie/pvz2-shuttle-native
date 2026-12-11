#ifndef SHUTTLE_LAUNCHER_SETTINGS_H
#define SHUTTLE_LAUNCHER_SETTINGS_H

#define SHUTTLE_SETTINGS_DIALOG 101
#define SHUTTLE_HIGH_QUALITY 1001

#ifndef RC_INVOKED
#include <windows.h>
DWORD shuttle_graphics_settings(BOOL edit);
#endif

#endif
