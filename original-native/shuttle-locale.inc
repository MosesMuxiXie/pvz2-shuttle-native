/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Windows Regional format supplies the Android locale and country values. */
#ifdef _WIN32
static void J_locale(tl_jcall *c)
{
    WCHAR locale_name[LOCALE_NAME_MAX_LENGTH];
    char locale[LOCALE_NAME_MAX_LENGTH * 4];
    if (!GetUserDefaultLocaleName(locale_name, LOCALE_NAME_MAX_LENGTH) ||
        !WideCharToMultiByte(CP_UTF8, 0, locale_name, -1, locale, sizeof locale, NULL, NULL)) {
        c->ret = vl(str("en_US"));
        return;
    }
    /* Android's Locale.toString uses underscores between locale subtags. */
    for (char *part = locale; *part; ++part)
        if (*part == '-') *part = '_';
    c->ret = vl(str(locale));
}

static void J_country(tl_jcall *c)
{
    WCHAR locale_name[LOCALE_NAME_MAX_LENGTH];
    WCHAR country_name[LOCALE_NAME_MAX_LENGTH];
    char country[LOCALE_NAME_MAX_LENGTH * 4];
    if (!GetUserDefaultLocaleName(locale_name, LOCALE_NAME_MAX_LENGTH) ||
        !GetLocaleInfoEx(locale_name, LOCALE_SISO3166CTRYNAME,
                         country_name, LOCALE_NAME_MAX_LENGTH) ||
        !WideCharToMultiByte(CP_UTF8, 0, country_name, -1, country,
                             sizeof country, NULL, NULL)) {
        c->ret = vl(str("US"));
        return;
    }
    c->ret = vl(str(country));
}
#else
#include <CoreFoundation/CoreFoundation.h>
static void shuttle_mac_locale_value(tl_jcall *c, CFStringRef key, bool language_tag)
{
    CFLocaleRef locale = CFLocaleCopyCurrent();
    CFStringRef value = locale ? (CFStringRef)CFLocaleGetValue(locale, key) : NULL;
    char utf8[128] = "";
    if (value) CFStringGetCString(value, utf8, sizeof utf8, kCFStringEncodingUTF8);
    char *options = strchr(utf8, '@');
    if (options) *options = 0;
    if (language_tag)
        for (char *p = utf8; *p; ++p) if (*p == '_') *p = '-';
    c->ret = vl(str(utf8));
    if (locale) CFRelease(locale);
}
static void J_locale(tl_jcall *c) { shuttle_mac_locale_value(c, kCFLocaleIdentifier, false); }
static void J_country(tl_jcall *c) { shuttle_mac_locale_value(c, kCFLocaleCountryCode, false); }
#endif
