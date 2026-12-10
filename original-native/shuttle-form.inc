/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifdef _WIN32
#include <wincrypt.h>
#endif
#include "consent-host.h"

typedef struct {
    jobj *platform;
    int64_t complete, event;
} shuttle_form;

typedef struct shuttle_form_message {
    struct shuttle_form_message *next;
    shuttle_form *form;
    int kind;
    char value[];
} shuttle_form_message;

static pthread_mutex_t form_lock = PTHREAD_MUTEX_INITIALIZER;
static shuttle_form_message *form_head, **form_tail = &form_head;

static void receive_form_message(int kind, const char *value, void *context)
{
    size_t len = value ? strlen(value) : 0;
    shuttle_form_message *msg = malloc(sizeof *msg + len + 1);
    if (!msg) return;
    msg->kind = kind;
    msg->form = context;
    msg->next = NULL;
    memcpy(msg->value, value ? value : "", len + 1);
    pthread_mutex_lock(&form_lock);
    *form_tail = msg;
    form_tail = &msg->next;
    pthread_mutex_unlock(&form_lock);
}

static void shuttle_poll_form(void)
{
    pthread_mutex_lock(&form_lock);
    shuttle_form_message *messages = form_head;
    form_head = NULL;
    form_tail = &form_head;
    pthread_mutex_unlock(&form_lock);
    while (messages) {
        shuttle_form_message *msg = messages;
        messages = msg->next;
        shuttle_form *form = msg->form;
        if (msg->kind == 1 || msg->kind == 2) {
            typedef void (*deliver_fn)(void *, jobj *, int64_t, jobj *);
            const bool event = msg->kind == 1;
            const char *name = event ? "onConsentEvent" : "onShowConsentComplete";
            deliver_fn fn = (deliver_fn)tl_jni_native(GLU_PLATFORM, name, "(JLjava/lang/String;)V");
            if (fn) {
                jobj *value = str(msg->value);
                fn(tl_jni_env(), form->platform, event ? form->event : form->complete, value);
                tl_jni_unref(value);
            }
        }
        if (msg->kind == 2 || msg->kind == 3) {
            typedef void (*delete_fn)(void *, jobj *, int64_t, int64_t);
            delete_fn release = (delete_fn)tl_jni_native(GLU_PLATFORM, "deleteConsentCallbacks", "(JJ)V");
            if (release) release(tl_jni_env(), form->platform, form->complete, form->event);
            tl_jni_unref(form->platform);
            free(form);
        }
        free(msg);
    }
}

static char *shuttle_replace_asset(char *input, const char *file, const char *mime)
{
    char uri[128], path[128], error[160];
    snprintf(uri, sizeof uri, "file:///android_asset/%s", file);
    snprintf(path, sizeof path, "assets/%s", file);
    size_t count = 0, keylen = strlen(uri);
    for (char *p = input; (p = strstr(p, uri)); p += keylen) count++;
    if (!count) return input;
    const tl_zip *zip = tl_ld_apk_at(0);
    const tl_zip_entry *entry = zip ? tl_zip_find(zip, path) : NULL;
    size_t n;
    const uint8_t *bytes;
    bool owned;
    if (!entry || !tl_zip_data(zip, entry, 4 << 20, &bytes, &n, &owned, error, sizeof error)) {
        free(input);
        return NULL;
    }
    char *data = NULL, *result = NULL;
#ifdef _WIN32
    DWORD length = 0, flags = CRYPT_STRING_BASE64 | CRYPT_STRING_NOCRLF;
    if (CryptBinaryToStringA(bytes, (DWORD)n, flags, NULL, &length)) {
        size_t prefix = strlen(mime);
        data = malloc(prefix + length);
        if (data) {
            memcpy(data, mime, prefix);
            if (!CryptBinaryToStringA(bytes, (DWORD)n, flags, data + prefix, &length)) {
                free(data);
                data = NULL;
            }
        }
    }
#else
    data = shuttle_mac_data_uri(mime, bytes, n);
#endif
    if (data) {
        size_t datalen = strlen(data);
        result = malloc(strlen(input) - count * keylen + count * datalen + 1);
        if (result) {
            char *dst = result, *src = input, *match;
            while ((match = strstr(src, uri))) {
                memcpy(dst, src, match - src);
                dst += match - src;
                memcpy(dst, data, datalen);
                dst += datalen;
                src = match + keylen;
            }
            strcpy(dst, src);
        }
        free(data);
    }
    if (owned) free((void *)bytes);
    free(input);
    return result;
}

static void J_consent_info(tl_jcall *c)
{
    const char *files[] = { "dialogborder.png", "purplebutton.png", "purplebutton_down.png",
                            "purplebutton_disabled.png", "cafeteria.ttf", "avenir.ttf" };
    char *info = strdup(S(c->args[3].l));
    for (size_t i = 0; info && i < sizeof files / sizeof files[0]; i++) {
        const char *prefix = strstr(files[i], ".png") ? "data:image/png;base64," : "data:font/ttf;base64,";
        info = shuttle_replace_asset(info, files[i], prefix);
    }
    jobj *asset = str("consentform.html");
    jvalue arg = vl(asset);
    tl_jcall read = { .args = &arg };
    J_read_glu_asset(&read);
    tl_jni_unref(asset);
    shuttle_form *form = malloc(sizeof *form);
    if (form) {
        form->platform = tl_jni_ref(c->self);
        form->complete = c->args[0].j;
        form->event = c->args[1].j;
        if (read.ret.l && info)
            shuttle_show_consent(S(read.ret.l), info, receive_form_message, form);
        else
            receive_form_message(3, NULL, form);
    }
    if (read.ret.l) tl_jni_unref(read.ret.l);
    free(info);
}
