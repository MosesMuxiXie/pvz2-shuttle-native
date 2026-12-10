/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "husk-tl-internal.h"

#define GLU_PLATFORM "csdk/glucentralservices/util/AndroidPlatform"
#define GLU_ANALYTICS "com/glu/plugins/gluanalytics/Analytics"

typedef struct shuttle_timer {
    struct shuttle_timer *next;
    uint64_t due;
    int64_t callback;
    jobj *platform;
} shuttle_timer;
static pthread_mutex_t shuttle_timer_lock = PTHREAD_MUTEX_INITIALIZER;
static shuttle_timer *shuttle_timers;

static uint64_t shuttle_ticks_ms(void)
{
#ifdef _WIN32
    return GetTickCount64();
#else
    struct timespec now;
    clock_gettime(CLOCK_MONOTONIC, &now);
    return (uint64_t)now.tv_sec * 1000 + now.tv_nsec / 1000000;
#endif
}

static void J_schedule_timer(tl_jcall *c)
{
    shuttle_timer *timer = malloc(sizeof *timer);
    if (!timer) { tl_jni_throw("java/lang/OutOfMemoryError", "scheduleEvent"); return; }
    timer->due = shuttle_ticks_ms() + (c->args[0].j > 0 ? c->args[0].j : 0);
    timer->callback = c->args[1].j;
    timer->platform = tl_jni_ref(c->self);
    pthread_mutex_lock(&shuttle_timer_lock);
    shuttle_timer **slot = &shuttle_timers;
    while (*slot && (*slot)->due <= timer->due) slot = &(*slot)->next;
    timer->next = *slot;
    *slot = timer;
    pthread_mutex_unlock(&shuttle_timer_lock);
}

/* Invoke callbacks on the game's event thread, after returning from scheduleEvent. */
static void shuttle_poll_form(void);
static void shuttle_run_timers(void)
{
    shuttle_poll_form();
    pthread_mutex_lock(&shuttle_timer_lock);
    shuttle_timer *timer = shuttle_timers;
    if (timer && timer->due <= shuttle_ticks_ms()) shuttle_timers = timer->next;
    else timer = NULL;
    pthread_mutex_unlock(&shuttle_timer_lock);
    if (!timer) return;
    typedef void (*callback_fn)(void *, jobj *, int64_t);
    callback_fn fn = (callback_fn)tl_jni_native(GLU_PLATFORM, "onTimerEvent", "(J)V");
    if (fn) fn(tl_jni_env(), timer->platform, timer->callback);
    else tl_log_line("shuttle: onTimerEvent callback unavailable");
    tl_jni_unref(timer->platform);
    free(timer);
}

static void J_read_glu_asset(tl_jcall *c)
{
    char path[512], err[160];
    const char *name = S(c->args[0].l);
    if (snprintf(path, sizeof path, "assets/%s", name) >= (int)sizeof path) return;
    const tl_zip *zip = tl_ld_apk_at(0);
    const tl_zip_entry *entry = zip ? tl_zip_find(zip, path) : NULL;
    const uint8_t *data;
    size_t size;
    bool owned;
    if (!entry || !tl_zip_data(zip, entry, 4 << 20, &data, &size, &owned, err, sizeof err)) return;
    char *copy = malloc(size + 1);
    if (copy) {
        memcpy(copy, data, size);
        copy[size] = 0;
        c->ret = vl(str(copy));
        free(copy);
    }
    if (owned) free((void *)data);
}

static void shuttle_map_view(tl_jcall *c, bool entries)
{
    nb_map *map = map_of(c);
    uint32_t count = map ? (uint32_t)map->n : 0;
    jobj *items = tl_jni_new_obj_array(tl_jni_class("java/lang/Object"), count);
    for (uint32_t i = 0; i < count; i++) {
        jobj *key = str(map->key[i]);
        if (entries) {
            jobj *entry = tl_jni_new_object(tl_jni_class("java/util/Map$Entry"));
            tl_jni_set_field(entry, "key", "Ljava/lang/Object;", vl(key));
            tl_jni_set_field(entry, "value", "Ljava/lang/Object;", vl(map->val[i]));
            items->oarr.v[i] = entry;
        } else items->oarr.v[i] = key;
    }
    jobj *set = tl_jni_new_object(tl_jni_class("shuttle/PreferenceSet"));
    set->native = items;
    c->ret = vl(set);
}
static void J_map_entries(tl_jcall *c) { shuttle_map_view(c, true); }
static void J_map_keys(tl_jcall *c) { shuttle_map_view(c, false); }
static void J_map_entry_key(tl_jcall *c) { c->ret = tl_jni_get_field(c->self, "key", "Ljava/lang/Object;"); }
static void J_map_entry_value(tl_jcall *c) { c->ret = tl_jni_get_field(c->self, "value", "Ljava/lang/Object;"); }
static void J_map_iterator(tl_jcall *c)
{
    jobj *items = c->self->native;
    c->ret = vl(tl_jni_new_list_iterator(items->oarr.v, items->oarr.len));
}
static void J_analytics_set_properties(tl_jcall *c)
{
    jobj *stored = tl_jni_get_field(c->self, "customProperties", "Ljava/util/Map;").l;
    if (!stored) {
        stored = map_new();
        tl_jni_set_field(c->self, "customProperties", "Ljava/util/Map;", vl(stored));
    }
    jobj *updates = c->args[0].l;
    nb_map *values = updates ? updates->native : NULL;
    for (int i = 0; values && i < values->n; i++) {
        jobj *key = str(values->key[i]);
        jvalue pair[] = { vl(key), vl(values->val[i]) };
        tl_jcall put = { .self = stored, .args = pair };
        J_map_put(&put);
        tl_jni_unref(key);
        if (put.ret.l) tl_jni_unref(put.ret.l);
        if (getenv("SHUTTLE_JNI_TRACE"))
            tl_log_line("shuttle: updated analytics property %s", values->key[i]);
    }
}

static void J_analytics_get_properties(tl_jcall *c)
{
    c->ret = tl_jni_get_field(c->self, "customProperties", "Ljava/util/Map;");
    if (!c->ret.l) c->ret = vl(map_new());
}

static void J_create_analytics(tl_jcall *c)
{
    jobj *analytics = tl_jni_new_object(tl_jni_class(GLU_ANALYTICS));
    /* The Windows host has no targeted advertising provider. The native SDK
     * queries this platform capability even when no advertising UI is shown. */
    jobj *props = map_new();
    jobj *key = str("internalTargetedAds");
    jvalue disabled = vz(0);
    jvalue boxed = tl_jni_call(tl_jni_class_object("java/lang/Boolean"), "valueOf",
                              "(Z)Ljava/lang/Boolean;", &disabled);
    jvalue pair[] = { vl(key), boxed };
    tl_jcall put = { .self = props, .args = pair };
    J_map_put(&put);
    tl_jni_unref(key);
    tl_jni_set_field(analytics, "customProperties", "Ljava/util/Map;", vl(props));
    c->ret = vl(analytics);
}

/* This Windows build has no regional CMP provider. Report availability to the
 * original consent controller, which decides which notices and forms apply. */
static void J_cmp_info(tl_jcall *c)
{
    typedef void (*cmp_fn)(void *, jobj *, int64_t, unsigned char);
    cmp_fn fn = (cmp_fn)tl_jni_native(GLU_PLATFORM, "onRequestCMPConsentInfoComplete", "(JZ)V");
    if (fn) fn(tl_jni_env(), c->self, c->args[0].j, 0);
}

#include "shuttle-form.inc"

static void J_platform_locale(tl_jcall *c)
{
#ifdef _WIN32
    WCHAR locale[LOCALE_NAME_MAX_LENGTH];
    char utf8[LOCALE_NAME_MAX_LENGTH * 4] = "";
    if (GetUserDefaultLocaleName(locale, LOCALE_NAME_MAX_LENGTH))
        WideCharToMultiByte(CP_UTF8, 0, locale, -1, utf8, sizeof utf8, NULL, NULL);
    c->ret = vl(str(utf8));
#else
    shuttle_mac_locale_value(c, kCFLocaleIdentifier, true);
#endif
}
static void J_platform_language(tl_jcall *c)
{
#ifdef _WIN32
    WCHAR language[16];
    char utf8[32] = "";
    if (GetLocaleInfoEx(LOCALE_NAME_USER_DEFAULT, LOCALE_SISO639LANGNAME, language, 16))
        WideCharToMultiByte(CP_UTF8, 0, language, -1, utf8, sizeof utf8, NULL, NULL);
    c->ret = vl(str(utf8));
#else
    shuttle_mac_locale_value(c, kCFLocaleLanguageCode, false);
#endif
}

/* The native SDK exchanges alternating keys and values, scoped by a named
 * Android preferences file. An empty key list requests the whole file. */
static char *shuttle_property_prefix(const char *group)
{
    size_t size = strlen(group) + 48;
    char *prefix = malloc(size);
    if (prefix) snprintf(prefix, size, "glu:%zu:%s:", strlen(group), group);
    return prefix;
}

static void J_glu_write_properties(tl_jcall *c)
{
    jobj *pairs = c->args[1].l;
    if (!pairs || pairs->kind != TL_K_OBJ_ARRAY || pairs->oarr.len % 2) return;
    char *prefix = shuttle_property_prefix(S(c->args[0].l));
    if (!prefix) return;
    for (uint32_t i = 0; i < pairs->oarr.len; i += 2) {
        const char *name = S(pairs->oarr.v[i]);
        char *key = malloc(strlen(prefix) + strlen(name) + 1);
        if (!key) break;
        strcpy(key, prefix);
        strcat(key, name);
        char *value = strdup(S(pairs->oarr.v[i+1]));
        if (value) cfg_put(key, (setting){ .val = value });
        free(key);
    }
    free(prefix);
    cfg_save();
}

static bool shuttle_property_requested(const jobj *keys, const char *name)
{
    if (!keys || !keys->oarr.len) return true;
    for (uint32_t j = 0; j < keys->oarr.len; j++)
        if (!strcmp(S(keys->oarr.v[j]), name)) return true;
    return false;
}

static void J_glu_read_properties(tl_jcall *c)
{
    const jobj *keys = c->args[1].l;
    if (keys && keys->kind != TL_K_OBJ_ARRAY) return;
    char *prefix = shuttle_property_prefix(S(c->args[0].l));
    if (!prefix) return;
    size_t len = strlen(prefix);
    pthread_mutex_lock(&CFG.mu);
    uint32_t count = 0;
    for (int i = 0; i < CFG.n; i++)
        if (CFG.v[i].val && !strncmp(CFG.v[i].key, prefix, len)
                && shuttle_property_requested(keys, CFG.v[i].key + len)) count++;
    jobj *pairs = tl_jni_new_obj_array(tl_jni_class("java/lang/String"), count * 2);
    if (pairs) {
        uint32_t index = 0;
        for (int i = 0; i < CFG.n; i++) {
            if (!CFG.v[i].val || strncmp(CFG.v[i].key, prefix, len)
                    || !shuttle_property_requested(keys, CFG.v[i].key + len)) continue;
            pairs->oarr.v[index++] = str(CFG.v[i].key + len);
            pairs->oarr.v[index++] = str(CFG.v[i].val);
        }
    }
    pthread_mutex_unlock(&CFG.mu);
    free(prefix);
    c->ret = vl(pairs);
}

static void shuttle_platform_install(void)
{
    static const char *classes[] = { GLU_PLATFORM, GLU_ANALYTICS,
        "csdk/glucentralservices/eventbus/ServerEventBus",
        "com/glu/plugins/gluanalytics/AnalyticsFactory", "com/glu/plugins/gluanalytics/GeoLocation",
        "com/glu/plugins/gluanalytics/PerfMeasure", "csdk/gluads/Reward" };
    for (size_t i = 0; i < sizeof classes / sizeof classes[0]; i++)
        tl_jni_declare(classes[i], "java/lang/Object");
    tl_jni_declare("shuttle/PreferenceSet", "java/util/Set");
    static const tl_jhle methods[] = {
        M("java/util/Map", "entrySet", J_map_entries), M("java/util/HashMap", "entrySet", J_map_entries),
        M("java/util/HashMap", "keySet", J_map_keys), M("java/util/Map", "keySet", J_map_keys),
        M("shuttle/PreferenceSet", "iterator", J_map_iterator),
        M("java/util/Map$Entry", "getKey", J_map_entry_key), M("java/util/Map$Entry", "getValue", J_map_entry_value),
        M(GLU_ANALYTICS, "getCustomProperties", J_analytics_get_properties),
        M(GLU_ANALYTICS, "setCustomProperties", J_analytics_set_properties),
        M(GLU_PLATFORM, "requestCMPConsentInfo", J_cmp_info), M(GLU_PLATFORM, "showConsent", J_consent_info),
        M(GLU_PLATFORM, "<init>", J_void), M(GLU_PLATFORM, "scheduleEvent", J_schedule_timer),
        M(GLU_PLATFORM, "getFromStringStore", J_config_read_str),
        M(GLU_PLATFORM, "setToStringStore", J_config_write_str),
        M(GLU_PLATFORM, "getLocale", J_platform_locale), M(GLU_PLATFORM, "getLanguage", J_platform_language),
        M(GLU_PLATFORM, "generateUUID", J_uuid), M(GLU_PLATFORM, "privateFilePath", J_data_folder),
        M(GLU_PLATFORM, "getApplicationID", J_package), M(GLU_PLATFORM, "getApplicationVersion", J_product_version_string),
        M(GLU_PLATFORM, "writeProperties", J_glu_write_properties), M(GLU_PLATFORM, "readProperties", J_glu_read_properties),
        M(GLU_PLATFORM, "readSharedProperty", J_config_read_str),
        M(GLU_PLATFORM, "readAssetAsString", J_read_glu_asset),
        M("com/glu/plugins/gluanalytics/AnalyticsFactory", "<init>", J_void),
        M("com/glu/plugins/gluanalytics/AnalyticsFactory", "createAnalytics", J_create_analytics),
        { NULL }
    };
    tl_jni_register_hle(methods);
}
