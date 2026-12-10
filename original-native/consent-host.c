/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "consent-host.h"

#include <shellapi.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>

typedef struct shuttle_consent shuttle_consent;
typedef void (CALLBACK *consent_event_fn)(void *, const char *, HRESULT);
typedef HRESULT (WINAPI *consent_open_fn)(HWND, const char *, const char *,
                                          consent_event_fn, void *, shuttle_consent **);
typedef void (WINAPI *consent_form_fn)(shuttle_consent *);

typedef struct {
    char *html;
    char *config;
    shuttle_consent_notify_fn notify;
    void *context;
} consent_request;

static SRWLOCK request_lock = SRWLOCK_INIT;
static HWND consent_owner;
static consent_request *pending_request;
static consent_request *active_request;

/* WebView2 can finish an asynchronous callback after its form has closed. */
static HMODULE consent_module;
static consent_open_fn open_form;
static consent_form_fn resize_form;
static consent_form_fn close_form;
static shuttle_consent *form;

static void free_request(consent_request *request)
{
    if (!request) return;
    free(request->html);
    free(request->config);
    free(request);
}

void shuttle_show_consent(const char *html, const char *config,
                          shuttle_consent_notify_fn notify, void *context)
{
    if (!notify) return;
    consent_request *request = calloc(1, sizeof(*request));
    if (request && html && config) {
        request->html = strdup(html);
        request->config = strdup(config);
        request->notify = notify;
        request->context = context;
        if (request->html && request->config) {
            AcquireSRWLockExclusive(&request_lock);
            bool posted = consent_owner && !pending_request && !active_request &&
                PostMessageW(consent_owner, SHUTTLE_WM_CONSENT_REQUEST, 0, 0);
            if (posted) pending_request = request;
            ReleaseSRWLockExclusive(&request_lock);
            if (posted) return;
        }
    }

    free_request(request);
    notify(SHUTTLE_CONSENT_CLOSED, NULL, context);
}

static HRESULT load_consent_module(void)
{
    if (consent_module) return S_OK;

    WCHAR path[32768];
    DWORD length = GetModuleFileNameW(NULL, path, ARRAYSIZE(path));
    if (!length) return HRESULT_FROM_WIN32(GetLastError());
    if (length >= ARRAYSIZE(path)) return HRESULT_FROM_WIN32(ERROR_BUFFER_OVERFLOW);
    WCHAR *filename = wcsrchr(path, L'\\');
    if (!filename) return E_FAIL;
    filename++;
    const WCHAR library[] = L"shuttle-consent.dll";
    if (ARRAYSIZE(library) > ARRAYSIZE(path) - (size_t)(filename - path))
        return HRESULT_FROM_WIN32(ERROR_BUFFER_OVERFLOW);
    memcpy(filename, library, sizeof(library));

    HMODULE module = LoadLibraryExW(path, NULL,
        LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_SYSTEM32);
    if (!module) return HRESULT_FROM_WIN32(GetLastError());
    open_form = (consent_open_fn)GetProcAddress(module, "shuttle_consent_open");
    resize_form = (consent_form_fn)GetProcAddress(module, "shuttle_consent_resize");
    close_form = (consent_form_fn)GetProcAddress(module, "shuttle_consent_close");
    if (!open_form || !resize_form || !close_form) {
        FreeLibrary(module);
        return E_NOINTERFACE;
    }
    consent_module = module;
    return S_OK;
}

static void finish_consent(int kind, const char *value)
{
    AcquireSRWLockExclusive(&request_lock);
    consent_request *request = active_request;
    active_request = NULL;
    ReleaseSRWLockExclusive(&request_lock);

    if (form) {
        shuttle_consent *closing = form;
        form = NULL;
        close_form(closing);
        if (consent_owner && GetActiveWindow() == consent_owner) SetFocus(consent_owner);
    }
    if (request) {
        request->notify(kind, value, request->context);
        free_request(request);
    }
}

static int hex_digit(unsigned char digit)
{
    if (digit >= '0' && digit <= '9') return digit - '0';
    if (digit >= 'a' && digit <= 'f') return digit - 'a' + 10;
    if (digit >= 'A' && digit <= 'F') return digit - 'A' + 10;
    return -1;
}

static bool decode_query_value(char *value)
{
    if (!value || !*value) return false;
    char *dest = value;
    for (const char *source = value; *source; source++) {
        if (*source != '%') {
            *dest++ = *source;
            continue;
        }
        if (!source[1] || !source[2]) return false;
        int hi = hex_digit((unsigned char)source[1]);
        int lo = hex_digit((unsigned char)source[2]);
        if (hi < 0 || lo < 0 || (!hi && !lo)) return false;
        *dest++ = (char)((hi << 4) | lo);
        source += 2;
    }
    *dest = '\0';
    return true;
}

static void open_browser(const char *url)
{
    size_t scheme = 0;
    if (!_strnicmp(url, "https://", 8)) scheme = 8;
    else if (!_strnicmp(url, "http://", 7)) scheme = 7;
    if (!scheme || !url[scheme] || strpbrk(url, "\r\n\t")) return;

    int length = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, url, -1, NULL, 0);
    if (length <= 0) return;
    WCHAR *wide = malloc((size_t)length * sizeof(*wide));
    if (!wide) return;
    if (MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, url, -1, wide, length))
        ShellExecuteW(consent_owner, L"open", wide, NULL, NULL, SW_SHOWNORMAL);
    free(wide);
}

static void CALLBACK consent_event(void *opaque, const char *uri, HRESULT status)
{
    consent_request *request = opaque;
    if (request != active_request) return;
    if (FAILED(status)) {
        if (status != HRESULT_FROM_WIN32(ERROR_CANCELLED))
            fprintf(stderr, "Consent display failed (0x%08lx)\n", (unsigned long)status);
        finish_consent(SHUTTLE_CONSENT_CLOSED, NULL);
        return;
    }
    const char origin[] = "consent://consent";
    if (!uri || _strnicmp(uri, origin, sizeof(origin) - 1)) return;
    const char *start = uri + sizeof(origin) - 1;
    if (*start == '/') start++;
    if (*start != '?') return;

    char *query = strdup(start + 1);
    if (!query) return;
    char *fragment = strchr(query, '#');
    if (fragment) *fragment = '\0';
    char *action = NULL;
    char *value = NULL;
    char *url = NULL;
    for (char *item = query, *next; item; item = next) {
        next = strchr(item, '&');
        if (next) *next++ = '\0';
        char *equals = strchr(item, '=');
        if (!equals) continue;
        *equals++ = '\0';
        if (!strcmp(item, "action")) action = equals;
        else if (!strcmp(item, "status")) value = equals;
        else if (!strcmp(item, "url")) url = equals;
    }

    if (action && !strcmp(action, "browser") && decode_query_value(url)) {
        open_browser(url);
    } else if (action && decode_query_value(value)) {
        if (!strcmp(action, "event")) {
            request->notify(SHUTTLE_CONSENT_EVENT, value, request->context);
        } else if (!strcmp(action, "dismiss")) {
            finish_consent(SHUTTLE_CONSENT_SUBMITTED, value);
        } else if (!strcmp(action, "load_complete") && strncmp(value, "Error:", 6) == 0) {
            fprintf(stderr, "Consent form could not load: %s\n", value);
            finish_consent(SHUTTLE_CONSENT_CLOSED, NULL);
        }
    }
    free(query);
}

void shuttle_consent_attach(HWND owner)
{
    AcquireSRWLockExclusive(&request_lock);
    consent_owner = owner;
    ReleaseSRWLockExclusive(&request_lock);
}

void shuttle_consent_dispatch(void)
{
    AcquireSRWLockExclusive(&request_lock);
    consent_request *request = pending_request;
    if (request) {
        pending_request = NULL;
        active_request = request;
    }
    ReleaseSRWLockExclusive(&request_lock);
    if (!request) return;

    HRESULT status = load_consent_module();
    if (SUCCEEDED(status)) {
        status = open_form(consent_owner, request->html, request->config,
                           consent_event, request, &form);
        if (SUCCEEDED(status) && !form) status = E_UNEXPECTED;
    }
    if (FAILED(status)) {
        fprintf(stderr, "Cannot open consent form (0x%08lx)\n", (unsigned long)status);
        finish_consent(SHUTTLE_CONSENT_CLOSED, NULL);
    }
}

bool shuttle_consent_visible(void) { return active_request != NULL; }

void shuttle_consent_fit(void)
{
    if (form) resize_form(form);
}

void shuttle_consent_detach(void)
{
    AcquireSRWLockExclusive(&request_lock);
    consent_owner = NULL;
    consent_request *request = pending_request;
    pending_request = NULL;
    ReleaseSRWLockExclusive(&request_lock);

    finish_consent(SHUTTLE_CONSENT_CLOSED, NULL);
    if (request) {
        request->notify(SHUTTLE_CONSENT_CLOSED, NULL, request->context);
        free_request(request);
    }
}
