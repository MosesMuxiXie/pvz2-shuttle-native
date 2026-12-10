/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef SHUTTLE_CONSENT_H
#define SHUTTLE_CONSENT_H

#include <windows.h>

#ifdef __cplusplus
extern "C" {
#endif

#ifdef SHUTTLE_CONSENT_BUILD
#define SHUTTLE_CONSENT_API __declspec(dllexport)
#else
#define SHUTTLE_CONSENT_API __declspec(dllimport)
#endif

typedef struct shuttle_consent shuttle_consent;

/*
 * Called on the opening thread. A form event supplies its UTF-8 consent:// URI
 * and S_OK. A host error supplies NULL and a failed HRESULT, including
 * HRESULT_FROM_WIN32(ERROR_CANCELLED) if the window is dismissed by Windows.
 * The URI pointer is valid for the duration of the callback.
 */
typedef void (CALLBACK *shuttle_consent_event_fn)(
    void *context, const char *uri_utf8, HRESULT error);

/*
 * Open on the parent's UI thread, with COM initialized as STA and a running
 * Win32 message loop. Pass NULL for a standalone window. The DLL copies both
 * NUL-terminated inputs. Load errors after S_OK arrive through the callback.
 */
SHUTTLE_CONSENT_API HRESULT WINAPI shuttle_consent_open(
    HWND parent, const char *html_utf8, const char *info_json_utf8,
    shuttle_consent_event_fn callback, void *context, shuttle_consent **out);

/* Call on the opening thread when the parent resizes or moves. */
SHUTTLE_CONSENT_API void WINAPI shuttle_consent_resize(shuttle_consent *form);

/*
 * Call once on the opening thread, including after a terminal callback.
 * Close consumes the handle, suppresses future callbacks, and may be called
 * from the callback. Keep the DLL loaded for the lifetime of the process.
 */
SHUTTLE_CONSENT_API void WINAPI shuttle_consent_close(shuttle_consent *form);

#ifdef __cplusplus
}
#endif

#endif
