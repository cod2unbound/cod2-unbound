/* See text_steps.py. Every text lies in a heap block of exactly its size. */
#include "common_types.h"
#include <assert.h>
#include <ctype.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#if COD2_CODX
#include "PC/qcommon/cod2x_url.h"
#include "PC/qcommon/join_link_parser.h"
static const char zpamPrefix[] = "zpam", zpamMapsPrefix[] = "zpam_maps_v";
#endif

/* The engine's own helpers, reduced to what these functions use. */
int I_strnicmp(const char *a, const char *b, int n) { return strncasecmp(a, b, n); }
int I_stricmp(const char *a, const char *b) { return strcasecmp(a, b); }
void I_strncpyz(char *to, const char *from, int size) { snprintf(to, size, "%s", from); }
char *I_strlwr(char *s) { for (char *p = s; *p; ++p) *p = tolower((unsigned char)*p); return s; }
int FS_FilenameCompare(const char *a, const char *b) { return strcasecmp(a, b); }
int Sys_Milliseconds(void) { return 1; }
int Com_sprintf(char *to, int size, const char *format, ...)
{
    va_list list;
    va_start(list, format);
    int n = vsnprintf(to, size, format, list);
    va_end(list);
    return n;
}
char *va(const char *format, ...)
{
    static char text[2][512];
    static int turn;
    va_list list;
    va_start(list, format);
    vsnprintf(text[turn ^= 1], sizeof text[0], format, list);
    va_end(list);
    return text[turn];
}
void SourceError(void *source, const char *format, ...) { assert(!"the tokens do merge"); }
void FreeMemory(void *block) { free(block); }
int numtokens;
static dvar_t profileValue;
const dvar_t *com_playerProfile = &profileValue;

static int dl_lastActivity, dl_responseStatus, dl_responseCoding, dl_responseWeak;
static long long dl_responseStart, dl_responseLength, dl_responseTotal;
static char dl_responseValidator[256];
static struct { char tag[256], date[64]; } dl_responseVersion;
enum { DL_CODING_NONE, DL_CODING_GZIP, DL_CODING_OTHER };

#include "text_steps_source.h"

/* A text in a block with no spare byte; the blocks live until the test ends. */
static char *T(const char *text)
{
    char *copy = malloc(strlen(text) + 1);
    return strcpy(copy, text);
}

static char *Fill(const char *head, char c, int count)
{
    char *text = malloc(strlen(head) + count + 1);
    strcpy(text, head);
    memset(text + strlen(head), c, count);
    text[strlen(head) + count] = '\0';
    return text;
}

static void InfoPairs(void)
{
    /* The one caller, CL_SystemInfoChanged, gives two 0x2000-byte blocks. */
    for (int count = 8190; count <= 9000; count += count < 8193 ? 1 : 807) {
        char *key = malloc(0x2000), *value = malloc(0x2000), *info = malloc(2 * count + 3);
        const char *head = info;
        info[0] = '\\';
        memset(info + 1, 'k', count);
        info[count + 1] = '\\';
        memset(info + count + 2, 'v', count);
        info[2 * count + 2] = '\0';
        Info_NextPair(&head, key, value);
        assert(strlen(key) == (count < 8191 ? count : 8191) && strlen(value) == strlen(key) && !*head);
        free(key); free(value); free(info);
    }
}

static void SystemInfoCommand(void)
{
    assert(!CL_SystemInfoFromCommand(T("")) && !CL_SystemInfoFromCommand(T("d")) &&
           !CL_SystemInfoFromCommand(T("d 1")) && !CL_SystemInfoFromCommand(T("d 2 a")));
    assert(!strcmp(CL_SystemInfoFromCommand(T("d 1 ")), ""));
    assert(!strcmp(CL_SystemInfoFromCommand(T("d 1 \\a\\b")), "\\a\\b"));
    assert(!CL_SystemInfoFromCommand(T("z 1 late")));
    assert(!CL_SystemInfoFromCommand(T("x 1 \\a")) && !CL_SystemInfoFromCommand(T("y 1 \\b")));
    assert(!strcmp(CL_SystemInfoFromCommand(T("z 1 \\c")), "\\a\\b\\c"));
    /* The parts together: the largest that fits, then one more. */
    assert(!CL_SystemInfoFromCommand(Fill("x 1 ", 'a', 0x1ffe)));
    assert(strlen(CL_SystemInfoFromCommand(T("z 1 b"))) == 0x1fff);
    assert(!CL_SystemInfoFromCommand(Fill("x 1 ", 'a', 0x1fff)) && !CL_SystemInfoFromCommand(T("z 1 b")));
}

static void MenuText(void)
{
    char *path = T("a//b\\\\\\c/"), *slashes = T("////");
    PC_CollapseIncludePathSeparators(path);
    assert(!strcmp(path, "a/b/c/")); /* it also makes every separator a "/" */
    PC_CollapseIncludePathSeparators(slashes);
    assert(!strcmp(slashes, "/"));

    /* "left" ## "right": the second text loses its opening quote. */
    static const char *const rows[][3] = { {"\"ab\"", "\"cd\"", "\"abcd\""}, {"\"\"", "\"\"", "\"\""} };
    for (int i = 0; i < 2; ++i) {
        token_t *t[3];
        for (int j = 0; j < 3; ++j) {
            t[j] = calloc(1, sizeof *t[j]);
            t[j]->type = 1;
            strcpy(t[j]->string, j == 1 ? "##" : rows[i][j ? 1 : 0]);
        }
        t[0]->next = t[1]; t[1]->next = t[2];
        token_t *first = t[0], *last = t[2];
        assert(PC_MergeTokenPaste(NULL, &first, &last) && first == last && !strcmp(first->string, rows[i][2]));
    }
}

static void FileNames(void)
{
    profileValue.current.string = "lantern";
    assert(FS_IsSavedConfig(T("players/lantern/config_mp.cfg")));
    assert(!FS_IsSavedConfig(T("players/")) && !FS_IsSavedConfig(T("players/lan")) &&
           !FS_IsSavedConfig(T("players/lantern")) && !FS_IsSavedConfig(T("players/lanterns/config_mp.cfg")));
    assert(NetHardening_ValidDownloadName(T("main/a.iwd"), 1) && NetHardening_ValidDownloadName(T("main/"), 0));
    assert(!NetHardening_ValidDownloadName(T("main/."), 0) && !NetHardening_ValidDownloadName(T("main/.."), 0) &&
           !NetHardening_ValidDownloadName(T("a\\..\\b"), 0));
#if COD2_CODX
    Cod2xURL url;
    assert(SV_Cod2xZpamManagedDownload(T("main/zpam409.iwd")) && SV_Cod2xZpamManagedDownload(T("main/zpam_maps_v2.iwd")));
    assert(!SV_Cod2xZpamManagedDownload(T("main/")) && !SV_Cod2xZpamManagedDownload(T("main/zpam")));
    assert(Cod2x_ParseURL(T("cod2x://connect/127.0.0.1:29999"), &url) && !strcmp(url.address, "127.0.0.1:29999"));
    assert(!Cod2x_ParseURL(T("cod2x://"), &url) && !Cod2x_ParseURL(T("cod2x:/"), &url));
#else
    assert(FS_iwIwd(T("main/localized_english_iw11"), "main") && !FS_iwIwd(T("main/localized_"), "main"));
    assert(!FS_iwIwd(T("main/localized_english"), "main") && !FS_iwIwd(T("mod/localized_x_iw11"), "main"));
    /* The longest prefix the 64-byte block takes, and one more. */
    for (int length = 52; length < 56; ++length) {
        char *base = Fill("", 'b', length), *name = malloc(length + 32);
        sprintf(name, "%s/localized_x_iw03", base);
        assert(FS_iwIwd(T(name), base) == (length + 1 + 10 < 64));
        free(name);
    }
#endif
}

static void Header(const char *text)
{
    DL_HeaderCb(T(text), 1, strlen(text), NULL);
}

static void DownloadHeaders(void)
{
    Header("HTTP/1.1 206 Partial\r\n");
    assert(dl_responseStatus == 206 && dl_responseTotal == -1);
    Header("HTTP/");
    assert(dl_responseStatus == 0);
    Header("HTTP/1.1 \r\n");
    assert(dl_responseStatus <= 0);
    Header("Content-Range: bytes 10-19/20\r\n");
    assert(dl_responseStart == 10 && dl_responseTotal == 20);
    Header("Content-Range: bytes */7\r\n");
    assert(dl_responseTotal == 7);
    Header("Content-Range: x/\r\n");
    assert(dl_responseTotal == -1);
    Header("Content-Range: bytes\r\n");
    assert(dl_responseTotal == -1);
    /* Longer than the 512-byte line: cut, never read past. */
    DL_HeaderCb(Fill("Content-Range: bytes ", '1', 600), 1, 621, NULL);
    assert(dl_responseTotal == -1);
}

int main(void)
{
    InfoPairs();
    SystemInfoCommand();
    MenuText();
    FileNames();
    DownloadHeaders();
    puts("text steps: PASS");
    return 0;
}
