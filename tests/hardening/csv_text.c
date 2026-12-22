/* A comma-separated table whose quote never closes. Production q_parse.c (whole
 * file) reads each text from memory of its exact size: it must stop at the end. */
#include "common_types.h"
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

extern void Com_BeginParseSession(const char *name);
extern void Com_EndParseSession(void);
extern void Com_SetCSV(int csv);
extern const char *Com_Parse(const char **text);

void Com_Error(errorParm_t code, const char *fmt, ...) { (void)code; fprintf(stderr, "Com_Error: %s\n", fmt); abort(); }
void Com_Printf(const char *fmt, ...) { (void)fmt; }
void I_strncpyz(char *dest, const char *src, int size) { snprintf(dest, size, "%s", src); }

static int failures;

static void Reads(const char *text, const char *first, const char *second)
{
    size_t size = strlen(text) + 1;
    char *exact = malloc(size), one[1100], two[1100] = "(end)";
    const char *at = exact;

    memcpy(exact, text, size);
    snprintf(one, sizeof(one), "%s", Com_Parse(&at));
    if (at)
        snprintf(two, sizeof(two), "%s", Com_Parse(&at));
    if (strcmp(one, first) || strcmp(two, second)) {
        printf("FAIL csv_text: %.40s: read '%.40s' and '%.40s'\n", text, one, two);
        ++failures;
    }
    if (at && at > exact + size) {
        printf("FAIL csv_text: %.40s: past the end\n", text);
        ++failures;
    }
    free(exact);
}

int main(void)
{
    static char longText[3000], longToken[1024];

    Com_BeginParseSession("table");
    Com_SetCSV(1);
    Reads("a,b", "a", "b");
    Reads("\"a,b\",c", "a,b", "c");
    Reads("\"say \"\"hi\"\"\",c", "say \"hi\"", "c");
    Reads("\"two\nlines\",c", "two\nlines", "c");
    Reads("\"\",c", "", "c");
    Reads("\"never closed", "never closed", "(end)");
    Reads("\"", "", "(end)");
    Reads("\"\"\"", "\"", "(end)");
    Reads("a,\"b", "a", "b");
    memset(longText, 'x', sizeof(longText) - 1);
    longText[0] = '"';
    memset(longToken, 'x', sizeof(longToken) - 1);
    Reads(longText, longToken, "(end)");
    Com_EndParseSession();
    return failures != 0;
}
