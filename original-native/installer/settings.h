#ifndef SHUTTLE_LAUNCHER_SETTINGS_H
#define SHUTTLE_LAUNCHER_SETTINGS_H

#define SHUTTLE_SETTINGS_DIALOG 101
#define SHUTTLE_HIGH_QUALITY 1001

#ifndef RC_INVOKED
#include <windows.h>
enum shuttle_settings_action { SETTINGS_APPLY, SETTINGS_EDIT, SETTINGS_CONSUME };
DWORD shuttle_graphics_settings(enum shuttle_settings_action action);
#endif

#endif
