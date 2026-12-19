/* SPDX-License-Identifier: GPL-2.0-or-later
 * Exercise the Windows CDN worker with deterministic WinHTTP responses.
 * No network connection, DNS change, or fixture is installed in the client. */
#include <assert.h>
#include <windows.h>
#include <winhttp.h>
#include <string.h>
#include <stdio.h>
#include "husk-tl-cdn.h"

static DWORD status, offset, mismatch;
static const char *payload;
static const wchar_t raw[] = L"HTTP/1.1 200 OK\r\nDate: Sat, 19 Dec 2026 12:00:00 GMT\r\nContent-Type: application/json\r\n";
static BOOL query(DWORD kind, void *buf, DWORD *bytes)
{
    if (kind == WINHTTP_QUERY_RAW_HEADERS_CRLF) {
        *bytes = sizeof raw;
        if (buf) memcpy(buf, raw, sizeof raw);
        return buf != NULL;
    }
    *(DWORD *)buf = kind == (WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER)
        ? status : (DWORD)strlen(payload) + mismatch;
    return TRUE;
}
static BOOL read_block(void *buf, DWORD len, DWORD *got)
{
    *got = (DWORD)strlen(payload) - offset;
    assert(*got <= len);
    memcpy(buf, payload + offset, *got);
    offset += *got;
    return TRUE;
}
static BOOL send_request(void)
{
    offset = 0;
    if (status) return TRUE;
    SetLastError(ERROR_WINHTTP_TIMEOUT);
    return FALSE;
}
#define WinHttpOpen(...) ((HINTERNET)1)
#define WinHttpSetTimeouts(...) TRUE
#define WinHttpConnect(...) ((HINTERNET)2)
#define WinHttpOpenRequest(...) ((HINTERNET)3)
#define WinHttpSetOption(h,o,v,n) ((o)==WINHTTP_OPTION_DISABLE_FEATURE && *(DWORD *)(v)==WINHTTP_DISABLE_REDIRECTS)
#define WinHttpAddRequestHeaders(...) TRUE
#define WinHttpSendRequest(...) send_request()
#define WinHttpReceiveResponse(...) TRUE
#define WinHttpQueryHeaders(h,k,n,b,s,i) query(k,b,s)
#define WinHttpReadData(h,b,n,r) read_block(b,n,r)
#define WinHttpCloseHandle(...) ((void)0)
static unsigned deny_rename;
static BOOL rename_cache(const char *from, const char *to, DWORD flags)
{
    if (deny_rename) {
        SetLastError(--deny_rename ? ERROR_SHARING_VIOLATION : ERROR_ACCESS_DENIED);
        return FALSE;
    }
    return MoveFileExA(from, to, flags);
}
#define MoveFileExA rename_cache
#include "husk-tl-cdn-win.c"

void tl_log_line(const char *fmt, ...) { (void)fmt; }
static tl_cdn_response *last;
static char tags[256];
void shuttle_network(uint64_t id, const char *name, const char *tag, const char *type,
                     const unsigned char *bytes, size_t n, int code)
{
    assert(id == 7 && name && !strcmp(name, "cdn_config.json.26.11"));
    strcat(tags, tag);
    strcat(tags, " ");
}
static void finished(uint64_t id, tl_cdn_response *r) { assert(id == 7); last = r; }
static void fetch(DWORD http, const char *body, const char *expected, const char *tags_expected)
{
    status = http;
    payload = body;
    last = NULL;
    tags[0] = 0;
    job *j = calloc(1, sizeof *j);
    j->url = _strdup("https://www.pvz2shuttle.cn/cdn_config.json.26.11");
    j->cache = _strdup("test-main");
    j->token = 7;
    j->done = finished;
    run(j);
    if (strcmp(tags, tags_expected)) fprintf(stderr, "http=%lu expected '%s', saw '%s'\n", http, tags_expected, tags);
    assert(!strcmp(tags, tags_expected));
    assert(!!last == !!expected);
    if (expected) {
        assert(last->cached == !!strstr(tags, "cache-hit"));
        assert(last->length == strlen(expected));
        assert(!memcmp(last->body, expected, last->length));
        tl_cdn_response_free(last);
    }
}
int main(void)
{
    assert(!tl_cdn_allowed_url("https://www.pvz2shuttle.cn.example/"));
    assert(!tl_cdn_allowed_url("http://www.pvz2shuttle.cn/"));
    assert(!tl_cdn_allowed_url("https://www.pvz2shuttle.cn:8443/"));
    assert(!tl_cdn_allowed_url("https://user@www.pvz2shuttle.cn/"));
    const char *good = "{\"version\":\"26.11\",\"resources\":[\"levels\"]}";
    const char *newer = "{\"version\":\"26.11\",\"resources\":[\"levels\",\"main\"]}";
    fetch(500, "", NULL, "NET-001 cache-miss ");
    fetch(200, good, good, "live ");
    fetch(200, "<!DOCTYPE html>", good, "NET-002 cache-hit ");
    fetch(200, "{\"error\":\"busy\"}", good, "NET-002 cache-hit ");
    fetch(302, "", good, "NET-001 cache-hit ");
    fetch(500, "", good, "NET-001 cache-hit ");
    fetch(0, "", good, "NET-001-timeout cache-hit ");
    mismatch = 1;
    fetch(200, newer, good, "NET-002 cache-hit ");
    mismatch = 0;
    deny_rename = 2;
    fetch(200, newer, newer, "live ");
    assert(!deny_rename);
    fetch(500, "", newer, "NET-001 cache-hit ");
    HANDLE reader = CreateFileA("test-main.cdn_config.json.26.11", GENERIC_READ,
                                FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
    assert(reader != INVALID_HANDLE_VALUE);
    fetch(200, good, good, "live cache-write-failed ");
    CloseHandle(reader);
    fetch(500, "", newer, "NET-001 cache-hit ");
    fetch(200, good, good, "live ");
    for (int i = 0; i < 10; ++i) {
        _putenv_s("TL_PVZ2_CDN", "offline");
        fetch(200, newer, good, "offline cache-hit ");
        _putenv_s("TL_PVZ2_CDN", "");
        fetch(200, newer, newer, "live ");
        fetch(200, good, good, "live ");
    }
    FILE *file = fopen("test-main.cdn_config.json.26.11", "wb");
    fputs("bad", file);
    fclose(file);
    fetch(500, "", NULL, "NET-001 cache-miss ");
    assert(GetFileAttributesA("test-main") == INVALID_FILE_ATTRIBUTES);
    return 0;
}
