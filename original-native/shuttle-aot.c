/* SPDX-License-Identifier: GPL-2.0-or-later
 * The release cache has one immutable module, one unit file and a coverage report.
 * Reconstruct canonical JSON from the files. Never trust paths from arbitrary JSON. */
#include "aot-format.h"
#include <openssl/evp.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <sys/stat.h>
#ifdef _WIN32
#include <windows.h>
#define SUFFIX ".dll"
#else
#include <dirent.h>
#define SUFFIX ".intel-macos.objs"
#endif

unsigned shuttle_aot_verified_functions;
static const char key[] = "bR2DWCxpncZLoYpddysrPIVNIMN+B25RxsEH5NeXM8E=";
static const char signature_field[] =
    ",\"signature\":{\"algorithm\":\"ed25519\",\"key_id\":\"r10-ed25519-20261215\",\"value\":\"";

static int authentic(const char *payload, size_t len, const char *encoded)
{
    unsigned char pub[33], sig[66], check[89];
    if (EVP_DecodeBlock(pub, (const unsigned char *)key, 44) != 33 ||
        EVP_DecodeBlock(sig, (const unsigned char *)encoded, 88) != 66 ||
        EVP_EncodeBlock(check, sig, 64) != 88 || memcmp(check, encoded, 88)) return 0;
    EVP_PKEY *pk = EVP_PKEY_new_raw_public_key(EVP_PKEY_ED25519, NULL, pub, 32);
    EVP_MD_CTX *ctx = EVP_MD_CTX_new();
    int ok = pk && ctx && EVP_DigestVerifyInit(ctx, NULL, NULL, NULL, pk) == 1 &&
             EVP_DigestVerify(ctx, sig, 64, (const unsigned char *)payload, len) == 1;
    EVP_MD_CTX_free(ctx);
    EVP_PKEY_free(pk);
    return ok;
}

static int regular(const char *path)
{
#ifdef _WIN32
    DWORD flags = GetFileAttributesA(path);
    return flags != INVALID_FILE_ATTRIBUTES && !(flags & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT));
#else
    struct stat s;
    return !lstat(path, &s) && S_ISREG(s.st_mode);
#endif
}

static int measure_stream(FILE *f, char hex[65], unsigned long long *size)
{
    if (!f) return 0;
    unsigned char buf[32768], digest[EVP_MAX_MD_SIZE];
    EVP_MD_CTX *ctx = EVP_MD_CTX_new();
    unsigned length = 0;
    int ok = ctx && EVP_DigestInit_ex(ctx, EVP_sha256(), NULL) == 1;
    *size = 0;
    while (ok) {
        size_t n = fread(buf, 1, sizeof buf, f);
        if (!n) break;
        *size += n;
        ok = EVP_DigestUpdate(ctx, buf, n) == 1;
    }
    ok = ok && *size && feof(f) && !ferror(f) && EVP_DigestFinal_ex(ctx, digest, &length) == 1 && length == 32;
    EVP_MD_CTX_free(ctx);
    fclose(f);
    if (ok) for (unsigned i = 0; i < length; ++i) snprintf(hex + 2*i, 3, "%02x", digest[i]);
    return ok;
}

static int measure(const char *path, char hex[65], unsigned long long *size)
{
    return regular(path) && measure_stream(fopen(path, "rb"), hex, size);
}

#ifdef _WIN32
/* Report only the digest. The executable may live under a personal directory. */
int shuttle_host_digest(char hex[65])
{
    wchar_t path[32768];
    DWORD n = GetModuleFileNameW(NULL, path, ARRAYSIZE(path));
    unsigned long long size;
    return n && n < ARRAYSIZE(path) && measure_stream(_wfopen(path, L"rb"), hex, &size);
}

static int matches_host(const char *path, const char verified_report[65])
{
    char report[8192], actual[65], digest[65];
    FILE *f = fopen(path, "rb");
    if (!f) return 0;
    size_t n = fread(report, 1, sizeof report, f);
    int ok = feof(f) && !ferror(f);
    fclose(f);
    if (!ok || !n || n >= sizeof report || memchr(report, 0, n)) return 0;
    report[n] = 0;
    unsigned char bytes[EVP_MAX_MD_SIZE];
    unsigned len = 0;
    if (!EVP_Digest(report, n, bytes, &len, EVP_sha256(), NULL) || len != 32) return 0;
    for (unsigned i = 0; i < len; ++i) snprintf(digest + 2*i, 3, "%02x", bytes[i]);
    if (strcmp(digest, verified_report)) return 0;
    const char prefix[] = "\"host_sha256\":\"";
    const char *entry = strstr(report, prefix);
    if (!entry || !shuttle_host_digest(actual)) return 0;
    entry += sizeof prefix - 1;
    return !strncmp(entry, actual, 64) && entry[64] == '"' && !strstr(entry + 65, prefix);
}
#endif

static int join(char path[4096], const char *dir, const char *name)
{
    int n = snprintf(path, 4096, "%s/%s", dir, name);
    return n > 0 && n < 4096;
}

/* The loader derives its module name independently. Reject an additional module
 * even if the one named in the signed record is still present. */
static int one_module(const char *dir, const char *name)
{
    unsigned count = 0;
#ifdef _WIN32
    WIN32_FIND_DATAA item;
    char pattern[4096];
    if (!join(pattern, dir, "*" SUFFIX)) return 0;
    HANDLE h = FindFirstFileA(pattern, &item);
    if (h == INVALID_HANDLE_VALUE) return 0;
    do {
        if (strcmp(item.cFileName, name)) { FindClose(h); return 0; }
        ++count;
    } while (FindNextFileA(h, &item));
    DWORD reason = GetLastError();
    FindClose(h);
    if (reason != ERROR_NO_MORE_FILES) return 0;
#else
    DIR *d = opendir(dir);
    if (!d) return 0;
    struct dirent *item;
    while ((item = readdir(d))) {
        size_t n = strlen(item->d_name);
        if (n < sizeof SUFFIX - 1 || strcmp(item->d_name + n - (sizeof SUFFIX - 1), SUFFIX)) continue;
        if (strcmp(item->d_name, name)) { closedir(d); return 0; }
        ++count;
    }
    closedir(d);
#endif
    return count == 1;
}

unsigned shuttle_verify_aot(const char *dir, const char *apk)
{
    char path[4096], manifest[8192], expected[4096], hex[4][65], module[64];
    unsigned long long size[4];
    if (!dir || !apk || !join(path, dir, "manifest.json") || !regular(path)) return 0;
    FILE *f = fopen(path, "rb");
    if (!f) return 0;
    size_t n = fread(manifest, 1, sizeof manifest, f);
    int ok = feof(f) && !ferror(f);
    fclose(f);
    if (!ok || !n || n >= sizeof manifest || memchr(manifest, 0, n)) return 0;
    manifest[n] = 0;
    char *field = strstr(manifest, signature_field);
    if (!field) return 0;
    char *sig = field + sizeof signature_field - 1;
    if (strlen(sig) < 90 || memcmp(sig + 88, "\"}", 2)) return 0;
    char encoded[88];
    memcpy(encoded, sig, sizeof encoded);
    memmove(field, sig + 90, strlen(sig + 90) + 1);
    n = strlen(manifest);
    if (!authentic(manifest, n, encoded)) return 0;
    const char prefix[] = "\"component\":\"module\",\"path\":\"";
    const char number[] = "\"functions_aot\":";
    char *start = strstr(manifest, prefix), *total = strstr(manifest, number);
    if (!start || !total) return 0;
    start += sizeof prefix - 1;
    if (strspn(start, "0123456789abcdef") != 32 || strncmp(start+32, SUFFIX "\"", sizeof SUFFIX)) return 0;
    memcpy(module, start, 32);
    memcpy(module + 32, SUFFIX, sizeof SUFFIX);
    unsigned long count = strtoul(total + sizeof number - 1, NULL, 10);
    if (count <= 65537 || count > 10000000 || !one_module(dir, module)) return 0;
    const char *names[] = {module, "library-jit.cache", "coverage-report.json"};
    for (unsigned i = 0; i < 3; ++i) {
        if (!join(path, dir, names[i]) || !measure(path, hex[i], &size[i])) {
            fprintf(stderr, "stage=06-aot status=failed detail=unreadable component=%s\n", names[i]);
            return 0;
        }
    }
    if (!measure(apk, hex[3], &size[3]) || strcmp(hex[3], AOT_APK)) {
        fputs("stage=06-aot status=failed detail=apk_mismatch\n", stderr);
        return 0;
    }
    int len = snprintf(expected, sizeof expected, AOT_FORMAT, module, hex[0], size[0], hex[1], size[1],
                       hex[2], size[2], (unsigned)count, (unsigned)count, hex[2]);
    if (len <= 0 || (size_t)len >= sizeof expected || n != (size_t)len || memcmp(expected, manifest, n)) {
        fputs("stage=06-aot status=failed detail=component_or_metadata_mismatch\n", stderr);
        return 0;
    }
#ifdef _WIN32
    if (!join(path, dir, "coverage-report.json") || !matches_host(path, hex[2])) {
        fputs("stage=06-aot status=failed detail=host_mismatch\n", stderr);
        return 0;
    }
    fputs("stage=06-aot status=ok detail=host_digest_verified\n", stderr);
#endif
    return (unsigned)count;
}
