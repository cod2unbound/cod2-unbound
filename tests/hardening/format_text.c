#include "common_types.h"
#include <assert.h>
#include <ctype.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int iCurrString;
static char szStrings[2][1024];
static dvar_t translate;
static const dvar_t *loc_translate = &translate;
static const dvar_t *loc_warnings;
static const dvar_t *loc_warningsAsErrors;

static int SEH_IsDigit(int c)
{
    return isdigit((unsigned char)c);
}

static const char *SE_GetString(const char *reference)
{
    if (strcmp(reference, "GREETING") == 0)
        return "Hello, &&1!";
    if (strcmp(reference, "PAIR") == 0)
        return "&&2 met &&1.";
    return NULL;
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

#include "format_text_source.h"

static void check_table_lines(void)
{
    char line[STRINGED_LINE_SIZE];
    const char *source = "REFERENCE LABEL // trailing comment\r\nENDMARKER";

    assert(CStringEdPackage_ReadLine(NULL, &source, line));
    assert(strcmp(line, "REFERENCE LABEL") == 0);
    assert(CStringEdPackage_ReadLine(NULL, &source, line));
    assert(strcmp(line, "ENDMARKER") == 0);
    assert(!CStringEdPackage_ReadLine(NULL, &source, line));

    char text[STRINGED_LINE_SIZE + sizeof("\nENDMARKER")];
    memset(text, 'a', STRINGED_LINE_SIZE);
    memcpy(text + STRINGED_LINE_SIZE, "\nENDMARKER", sizeof("\nENDMARKER"));
    source = text;
    assert(CStringEdPackage_ReadLine(NULL, &source, line));
    assert(strlen(line) == sizeof(line) - 1);
    assert(CStringEdPackage_ReadLine(NULL, &source, line));
    assert(strcmp(line, "ENDMARKER") == 0);
}

static void check_localized_messages(void)
{
    translate.current.enabled = 1;
    assert(strcmp(SEH_LocalizeTextMessage("GREETING\x15" "Ada", "test", LOCMSG_SAFE), "Hello, Ada!") == 0);
    assert(strcmp(SEH_LocalizeTextMessage("PAIR\x15" "Ada\x15" "Bea", "test", LOCMSG_SAFE), "Bea met Ada.") == 0);
    assert(SEH_LocalizeTextMessage("UNKNOWN", "test", LOCMSG_NOERR) == NULL);

    char text[sizeof(szStrings[0]) + 1];
    memset(text, 'a', sizeof(text) - 1);
    text[sizeof(text) - 1] = '\0';
    translate.current.enabled = 0;
    const char *result = SEH_LocalizeTextMessage(text, "test", LOCMSG_SAFE);
    assert(strlen(result) == sizeof(szStrings[0]) - 1);
    assert(memcmp(result, text, strlen(result)) == 0);
}

int main(void)
{
    check_table_lines();
    check_localized_messages();
    puts("format text: line advancement, translated arguments, and clipped text pass");
    return 0;
}
