#include "common_types.h"
#include <assert.h>
#include <ctype.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static dvar_t translate = { .current.enabled = 1 };
static const dvar_t *loc_translate = &translate;
static const dvar_t *loc_warnings;
static const dvar_t *loc_warningsAsErrors;
static int iCurrString;
static char szStrings[2][1024];
static unsigned int runeData[13 + 256];
static const char *translationKey;
static const char *translationValue;
void *__DefaultRuneLocale = runeData;

static int SEH_IsDigit(int c)
{
    return (unsigned int)c <= 0xff && (runeData[13 + c] & 4);
}

static const char *SE_GetString(const char *key)
{
    return translationKey && strcmp(key, translationKey) == 0 ? translationValue : NULL;
}

static void Com_Printf(const char *fmt, ...)
{
    (void)fmt;
}

static void Com_Error(int code, const char *fmt, ...)
{
    fprintf(stderr, "unexpected error %d: %s\n", code, fmt);
    abort();
}

static char *va(const char *format, ...)
{
    static char text[1024];
    va_list args;
    va_start(args, format);
    int written = vsnprintf(text, sizeof(text), format, args);
    va_end(args);
    assert(written >= 0 && (size_t)written < sizeof(text));
    return text;
}

/* Compare the former UI function's completed substitution before the final
   handoff, where the old implementation treated the result as a format. */
static const char *baseline_ui_output(const char *text)
{
    static char result[1024];
    assert(strlen(text) < sizeof(result));
    memcpy(result, text, strlen(text) + 1);
    return result;
}

#include "format_compat_source.h"

static void compare_localization(const char *input)
{
    const char *old = Baseline_SEH_LocalizeTextMessage(input, "compat", LOCMSG_SAFE);
    const char *current = SEH_LocalizeTextMessage(input, "compat", LOCMSG_SAFE);
    if (strcmp(old, current) != 0) {
        fprintf(stderr, "localization differs for %s\nold: %s\nnew: %s\n", input, old, current);
        abort();
    }
}

static const char *insertions[] = {"Ana", "Bob", "Cal", "Dia", "Eli", "Flo", "Gus", "Hal", "Ira"};

static void check_translated_arguments(const char *key, int count)
{
    char input[1024];
    size_t length = strlen(key);
    assert(length < sizeof(input));
    memcpy(input, key, length + 1);
    for (int i = 0; i < count; ++i) {
        int size = snprintf(input + length, sizeof(input) - length, "\x15%s", insertions[i]);
        assert(size > 0 && (size_t)size < sizeof(input) - length);
        length += size;
    }
    compare_localization(input);
}

static void check_generated_insertions(void)
{
    char pattern[128];
    char expected[128];
    translationKey = "COMPAT_GENERATED";
    translationValue = pattern;

    for (int count = 1; count <= 9; ++count) {
        for (int reverse = 0; reverse <= 1; ++reverse) {
            char *nextPattern = pattern;
            char *nextExpected = expected;
            for (int i = 0; i < count; ++i) {
                int index = reverse ? count - i - 1 : i;
                nextPattern += snprintf(nextPattern, sizeof(pattern) - (nextPattern - pattern),
                                        "[&&%d]", index + 1);
                nextExpected += snprintf(nextExpected, sizeof(expected) - (nextExpected - expected),
                                         "[%s]", insertions[index]);
            }
            check_translated_arguments(translationKey, count);
            assert(strcmp(szStrings[iCurrString], expected) == 0);
        }
    }
    translationKey = translationValue = NULL;
    assert(strcmp(SEH_LocalizeTextMessage("\x15" "Base &&2\x15" " tail", "compat", LOCMSG_SAFE),
                  "Base &&2 tail") == 0);
}

static int stockLineCount;
static int stockValueCount;
static int stockArgumentCount;

static void check_stock_value(const char *reference, const char *value)
{
    ++stockValueCount;
    char input[1024];
    assert(strlen(value) + 3 <= sizeof(input));
    assert(!strpbrk(value, "\x14\x15\x16"));
    translationKey = reference;
    translationValue = value;
    compare_localization(reference);
    snprintf(input, sizeof(input), "\x15%s", value);
    compare_localization(input);
    snprintf(input, sizeof(input), "\x15\x16%s", value);
    compare_localization(input);

    ConversionArguments arguments = {.argCount = 9};
    for (int i = 0; i < arguments.argCount; ++i)
        arguments.args[i] = insertions[i];
    unsigned int markers = 0;
    int count = 0;
    for (const char *marker = value; (marker = strstr(marker, "&&")); ++marker) {
        int n = marker[2] - '1';
        assert(n >= 0 && n < arguments.argCount);
        markers |= 1u << n;
        if (count <= n)
            count = n + 1;
    }
    assert(strcmp(Baseline_UI_ReplaceConversions(value, &arguments),
                  UI_ReplaceConversions(value, &arguments)) == 0);
    if (count > 0 && markers == (1u << count) - 1) {
        ++stockArgumentCount;
        check_translated_arguments(reference, count);
    }
    translationKey = translationValue = NULL;
}

static void check_stock_file(const char *path)
{
    FILE *file = fopen(path, "rb");
    assert(file && fseek(file, 0, SEEK_END) == 0);
    long length = ftell(file);
    assert(length >= 0 && fseek(file, 0, SEEK_SET) == 0);
    char *text = malloc((size_t)length + 1);
    assert(text && fread(text, 1, length, file) == (size_t)length && fclose(file) == 0);
    text[length] = '\0';

    const char *old = text;
    const char *current = text;
    char oldLine[STRINGED_LINE_SIZE];
    char line[STRINGED_LINE_SIZE];
    char reference[256] = "";
    while (CStringEdPackage_ReadLine(NULL, &current, line)) {
        assert(Baseline_CStringEdPackage_ReadLine(NULL, &old, oldLine));
        assert(old == current && strcmp(oldLine, line) == 0);
        ++stockLineCount;
        if (strncmp(line, "REFERENCE", 9) == 0) {
            assert(sscanf(line + 9, "%255s", reference) == 1);
        } else if (strncmp(line, "LANG_", 5) == 0) {
            char *value = strchr(line, '"');
            char *end = strrchr(line, '"');
            assert(*reference && value && end > value);
            *end = '\0';
            ++value;
            for (char *escape = value; (escape = strstr(escape, "\\n")); ++escape) {
                *escape = '\n';
                memmove(escape + 1, escape + 2, strlen(escape + 2) + 1);
            }
            check_stock_value(reference, value);
        }
    }
    assert(!Baseline_CStringEdPackage_ReadLine(NULL, &old, oldLine));
    free(text);
}

int main(int argc, char **argv)
{
    for (int c = '0'; c <= '9'; ++c)
        runeData[13 + c] = 0x404;
    check_generated_insertions();
    for (int i = 1; i < argc; ++i)
        check_stock_file(argv[i]);
    printf("format compatibility: 18 generated cases, %d stock files, %d lines, "
           "%d values, %d stock values with insertions\n",
           argc - 1, stockLineCount, stockValueCount, stockArgumentCount);
    return 0;
}
