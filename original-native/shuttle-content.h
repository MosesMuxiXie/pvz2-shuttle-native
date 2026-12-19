/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef SHUTTLE_CONTENT_H
#define SHUTTLE_CONTENT_H
#include <stdbool.h>
#include <stdint.h>
#include <string.h>
#include <strings.h>
#include <stdio.h>
#include <zlib.h>
#include "yyjson.h"

/* These names are also the only strings copied from URLs into diagnostics or
 * cache filenames. No query, fragment, credentials or redirects are retained. */
static inline const char *shuttle_resource(const char *url)
{
    static const char *const names[] = {
        "main.tar.26.11", "cdn_config.json.26.11", "forceupdateconfig.json",
        "levels_lod.tar.26.11", "levels_challenges.tar.26.11",
        "levels_joust.tar.26.11", "levels_rifts.tar.26.11"
    };
    const char *p = url && !strncmp(url, "https://", 8) ? strchr(url + 8, '/') : NULL;
    if (!p) return NULL;
    ++p;
    size_t n = strcspn(p, "?#");
    for (size_t i = 0; i < sizeof names / sizeof *names; i++)
        if (n == strlen(names[i]) && !memcmp(p, names[i], n)) return names[i];
    return NULL;
}

static inline bool shuttle_config(const unsigned char *p, size_t n)
{
    if (!p || !n || n > 2 * 1024 * 1024) return false;
    yyjson_doc *doc = yyjson_read((const char *)p, n, 0);
    if (!doc) return false;
    yyjson_val *root = yyjson_doc_get_root(doc);
    bool valid = false;
    size_t i, count;
    yyjson_val *key, *value;
    yyjson_obj_foreach(root, i, count, key, value) {
        const char *name = yyjson_get_str(key);
        if (!strcasecmp(name, "error") || !strcasecmp(name, "errors") || !strcasecmp(name, "exception") ||
            (!strcasecmp(name, "success") && yyjson_is_false(value)) ||
            (!strcasecmp(name, "status") && yyjson_is_int(value) && yyjson_get_sint(value) >= 400)) {
            valid = false;
            break;
        }
        if (!*name || !strcasecmp(name, "message") || !strcasecmp(name, "status") ||
            !strcasecmp(name, "code") || !strcasecmp(name, "success")) continue;
        /* A bare version/error envelope is not a configuration. Accept the
         * guest's object list, a resource map or explicit update settings. */
        if (!strcasecmp(name, "objects")) {
            if (!yyjson_arr_size(value)) { valid = false; break; }
            size_t j, len;
            yyjson_val *item;
            yyjson_arr_foreach(value, j, len, item) {
                if (!yyjson_obj_size(yyjson_obj_get(item, "objdata")) ||
                    !yyjson_is_str(yyjson_obj_get(item, "objclass"))) {
                    yyjson_doc_free(doc);
                    return false;
                }
            }
            valid = true;
        } else if (yyjson_obj_size(value) || yyjson_arr_size(value) ||
                   (!strcasecmp(name, "ForceUpdate") && yyjson_is_bool(value)) ||
                   ((!strcasecmp(name, "ClientVersion") || !strcasecmp(name, "MinVersion") ||
                     !strcasecmp(name, "LatestVersion") || !strcasecmp(name, "CDNConfig") ||
                     !strcasecmp(name, "BaseURL")) && (yyjson_get_len(value) || yyjson_is_uint(value)))) {
            valid = true;
        }
    }
    yyjson_doc_free(doc);
    return valid;
}

static inline bool shuttle_octal(const unsigned char *field, size_t n, uint64_t *value)
{
    *value = 0;
    while (n && *field == ' ') { ++field; --n; }
    if (!n || *field < '0' || *field > '7') return false;
    while (n && *field >= '0' && *field <= '7') {
        *value = *value * 8 + (*field++ - '0');
        --n;
    }
    while (n--) if (*field++ != 0 && field[-1] != ' ') return false;
    return true;
}

/* Check the gzip CRC, tar header checksums, sizes, record boundaries and two
 * end blocks without retaining a second copy of the expanded archive. */
static inline bool shuttle_tar(const unsigned char *p, size_t n)
{
    if (!p || n < 2 || n > 64u * 1024 * 1024) return false;
    const bool gzip = p[0] == 31 && p[1] == 139;
    z_stream z = {0};
    if (gzip && inflateInit2(&z, MAX_WBITS + 16) != Z_OK) return false;
    z.next_in = (Bytef *)p;
    z.avail_in = (uInt)n;
    unsigned char block[512];
    const unsigned char zero[512] = {0};
    unsigned zeros = 0, files = 0;
    uint64_t skip = 0;
    int rc = Z_OK;
    bool ok = false;
    for (unsigned i = 0; i < 262144 && rc == Z_OK; i++) {
        if (gzip) {
            z.next_out = block;
            z.avail_out = sizeof block;
            rc = inflate(&z, Z_NO_FLUSH);
            if (rc == Z_STREAM_END && z.avail_out == sizeof block) break;
            if ((rc != Z_OK && rc != Z_STREAM_END) || z.avail_out) goto done;
        } else {
            if (n < sizeof block) goto done;
            memcpy(block, p, sizeof block);
            p += sizeof block;
            n -= sizeof block;
            if (!n) rc = Z_STREAM_END;
        }
        if (skip) { --skip; continue; }
        if (!memcmp(block, zero, sizeof block)) { ++zeros; continue; }
        if (zeros || !block[0] || block[0] == '/' || block[0] == '\\') goto done;
        if (block[156] && block[156] != '0' && block[156] != '5') goto done;
        /* Validate the ustar prefix and name separately before handing the
         * archive off to the original reader. Reject links and parent paths. */
        for (unsigned field = 0; field < 2; ++field) {
            const unsigned char *part = block + (field ? 345 : 0);
            unsigned limit = field ? 155 : 100;
            for (unsigned k = 0; k < limit && part[k]; ++k) {
                if (part[k] == '\\' || part[k] == ':' || (!k && part[k] == '/')) goto done;
                if ((!k || part[k-1] == '/') && k + 1 < limit && part[k] == '.' && part[k+1] == '.' &&
                    (k + 2 == limit || !part[k+2] || part[k+2] == '/')) goto done;
            }
        }
        uint64_t size, expected, sum = 0;
        if (!shuttle_octal(block + 124, 12, &size) || !shuttle_octal(block + 148, 8, &expected)) goto done;
        for (unsigned j = 0; j < sizeof block; ++j)
            sum += (j >= 148 && j < 156) ? 32 : block[j];
        if (sum != expected) goto done;
        if ((!block[156] || block[156] == '0') && size) ++files;
        skip = (size + 511) / 512;
    }
    ok = rc == Z_STREAM_END && (!gzip || !z.avail_in) && files && zeros >= 2 && !skip;
done:
    if (gzip) inflateEnd(&z);
    return ok;
}

static inline bool shuttle_valid(const char *name, const char *type, const unsigned char *data, size_t n)
{
    if (!data || !n || n > 64u * 1024 * 1024) return false;
    if (type && (!*type || !strncasecmp(type, "text/html", 9) || !strncasecmp(type, "application/xhtml", 17))) return false;
    size_t i = 0;
    while (i < n && (data[i] == ' ' || data[i] == '\t' || data[i] == '\r' || data[i] == '\n')) ++i;
    if (i == n || data[i] == '<') return false;
    if (!name) return true;
    if (strstr(name, ".json")) return shuttle_config(data, n);
    return shuttle_tar(data, n);
}
#endif
