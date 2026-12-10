/* SPDX-License-Identifier: GPL-2.0-or-later */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>
#include <string.h>

typedef struct jobj {
    const char *value;
} jobj;

typedef union {
    jobj *l;
} test_value;

typedef struct tl_jcall {
    test_value ret;
} tl_jcall;

static jobj test_strings[2];
static char test_string_values[2][LOCALE_NAME_MAX_LENGTH * 4];
static size_t test_string_count;

static jobj *str(const char *value)
{
    if (test_string_count >= sizeof test_strings / sizeof test_strings[0]) return NULL;
    size_t index = test_string_count++;
    snprintf(test_string_values[index], sizeof test_string_values[index], "%s", value ? value : "");
    test_strings[index].value = test_string_values[index];
    return &test_strings[index];
}

static test_value vl(jobj *value)
{
    test_value result = { .l = value };
    return result;
}

static const char *S(const jobj *value)
{
    return value && value->value ? value->value : "";
}

#include "shuttle-locale.inc"

int main(void)
{
    WCHAR regional_name[LOCALE_NAME_MAX_LENGTH];
    WCHAR country_name[LOCALE_NAME_MAX_LENGTH];
    char expected_locale[LOCALE_NAME_MAX_LENGTH * 4];
    char expected_country[LOCALE_NAME_MAX_LENGTH * 4];

    if (!GetUserDefaultLocaleName(regional_name, LOCALE_NAME_MAX_LENGTH) ||
        !WideCharToMultiByte(CP_UTF8, 0, regional_name, -1, expected_locale,
                             sizeof expected_locale, NULL, NULL) ||
        !GetLocaleInfoEx(regional_name, LOCALE_SISO3166CTRYNAME, country_name,
                         LOCALE_NAME_MAX_LENGTH) ||
        !WideCharToMultiByte(CP_UTF8, 0, country_name, -1, expected_country,
                             sizeof expected_country, NULL, NULL)) {
        fprintf(stderr, "Could not read Windows Regional format locale data.\n");
        return 2;
    }

    for (char *part = expected_locale; *part; ++part)
        if (*part == '-') *part = '_';

    tl_jcall locale = {0};
    tl_jcall country = {0};
    J_locale(&locale);
    J_country(&country);

    const char *actual_locale = S(locale.ret.l);
    const char *actual_country = S(country.ret.l);
    printf("Windows regional locale=%s; game locale=%s; country=%s\n",
           expected_locale, actual_locale, actual_country);
    return strcmp(actual_locale, expected_locale) ||
           strcmp(actual_country, expected_country);
}
