/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef SHUTTLE_CONSENT_HOST_H
#define SHUTTLE_CONSENT_HOST_H

#include <stdbool.h>
#include <stddef.h>
#ifdef _WIN32
#include <windows.h>

#define SHUTTLE_WM_CONSENT_REQUEST (WM_APP + 1)
#endif

#ifdef __cplusplus
extern "C" {
#endif

enum {
    SHUTTLE_CONSENT_EVENT = 1,
    SHUTTLE_CONSENT_SUBMITTED = 2,
    SHUTTLE_CONSENT_CLOSED = 3,
};

typedef void (*shuttle_consent_notify_fn)(int kind, const char *value, void *context);

/* The strings are copied before this call returns. Notifications run on the
 * window thread, except if the request cannot be queued. The notification
 * value is valid only for the duration of the call. */
void shuttle_show_consent(const char *html, const char *config,
                          shuttle_consent_notify_fn notify, void *context);

/* These functions belong to the window's STA thread. */
#ifdef _WIN32
void shuttle_consent_attach(HWND owner);
void shuttle_consent_dispatch(void);
void shuttle_consent_fit(void);
void shuttle_consent_detach(void);
#endif
#if defined(_WIN32) || defined(__APPLE__)
bool shuttle_consent_visible(void);
#endif
#ifdef __APPLE__
char *shuttle_mac_data_uri(const char *mime, const unsigned char *bytes, size_t size);
#endif
#ifdef __cplusplus
}
#endif

#endif
