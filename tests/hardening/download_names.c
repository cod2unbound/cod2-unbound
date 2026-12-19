/* What a server sends for names and addresses that do not fit, and which files
 * a CoD2x server sends to its web address with its own downloads switched off
 * (src/PC/server_mp/sv_client_mp.c: SV_BeginDownload_f, SV_WriteDownloadToClient,
 * SV_WWWRedirectClient).
 *
 * - A request whose name is longer than the 64-byte field is refused with a
 *   line in the server's console and a reason for the player. The original cut
 *   the name short and looked for the cut name.
 * - A web address plus the file name that would be cut short is not sent: the
 *   server sends the file itself, with a line in its console.
 * - CoD2x edition: with sv_allowDownload 0 only zPAM's own packs go to the web
 *   address; the host's own files are refused as the switch says. The Original
 *   edition keeps the original's order (every file goes to the web address). */
#include "common_types.h"
#include "imports.h"
#include "PC/qcommon/net_hardening.h"
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int failures;

#define CHECK(expr)                                                        \
    do {                                                                   \
        if (!(expr)) {                                                     \
            fprintf(stderr, "%s:%d: failed: %s\n", __FILE__, __LINE__, #expr); \
            ++failures;                                                    \
        }                                                                  \
    } while (0)

serverStatic_t svs;
void *imp_svs = &svs;
static dvar_t allowDownloadDvar, pureDvar, maxRateDvar, wwwDownloadDvar, baseUrlDvar, disconnectedDvar;
static const dvar_t *allowDownloadPtr = &allowDownloadDvar;
static const dvar_t *purePtr = &pureDvar;
static const dvar_t *maxRatePtr = &maxRateDvar;
void *imp_sv_allowDownload = &allowDownloadPtr;
void *imp_sv_pure = &purePtr;
void *imp_sv_maxRate = &maxRatePtr;
const dvar_t *sv_wwwDownload = &wwwDownloadDvar;
const dvar_t *sv_wwwBaseURL = &baseUrlDvar;
const dvar_t *sv_wwwDlDisconnected = &disconnectedDvar;

static const char *referenced;
static const char *argument;
static char opened[256];
static char console[4096];
static char lastString[1024];
static char redirectURL[1024];
static int redirects;

void Com_Printf(const char *fmt, ...)
{
    va_list ap;
    size_t used = strlen(console);
    va_start(ap, fmt);
    vsnprintf(console + used, sizeof(console) - used, fmt, ap);
    va_end(ap);
}
void Com_DPrintf(const char *fmt, ...) { (void)fmt; }
int Com_sprintf(char *dest, int size, const char *fmt, ...)
{
    va_list ap;
    int n;
    va_start(ap, fmt);
    n = vsnprintf(dest, (size_t)size, fmt, ap);
    va_end(ap);
    return n;
}
char *va(const char *fmt, ...)
{
    static char text[4096];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(text, sizeof(text), fmt, ap);
    va_end(ap);
    return text;
}
void I_strncpyz(char *dest, const char *src, int destsize)
{
    snprintf(dest, (size_t)destsize, "%s", src);
}
const char *Dvar_GetString(const char *name)
{
    CHECK(strcmp(name, "sv_referencedIwdNames") == 0);
    return referenced;
}
char *SV_Cmd_Argv(int arg)
{
    CHECK(arg == 1);
    return (char *)argument;
}
qboolean FS_iwIwd(char *iwd, char *base) { (void)iwd; (void)base; return 0; }
int FS_SV_FOpenFileRead(const char *filename, fileHandle_t *fp)
{
    snprintf(opened, sizeof(opened), "%s", filename);
    *fp = 7;
    return 5000;
}
void FS_FCloseFile(fileHandle_t f) { (void)f; }
int FS_Read(void *buffer, int len, fileHandle_t f)
{
    (void)f;
    memset(buffer, 'd', (size_t)len);
    return len;
}
void *Z_MallocInternal(int size) { return calloc(1, (size_t)size); }
void Z_FreeInternal(void *ptr) { free(ptr); }
void MSG_WriteByte(msg_t *msg, int c) { (void)msg; (void)c; }
void MSG_WriteShort(msg_t *msg, int c) { (void)msg; (void)c; }
void MSG_WriteLong(msg_t *msg, int c) { (void)msg; (void)c; }
void MSG_WriteString(msg_t *msg, const char *s)
{
    (void)msg;
    snprintf(lastString, sizeof(lastString), "%s", s);
    if (!strncmp(s, "http", 4))
        snprintf(redirectURL, sizeof(redirectURL), "%s", s);
}
void MSG_WriteData(msg_t *buf, const void *data, int length) { (void)buf; (void)data; (void)length; }
/* zPAM's own packs, by name (cod2x_zpam.c). */
int SV_Cod2xZpamManagedDownload(const char *name)
{
    return !strncmp(name, "main/zpam", 9);
}

static inline int SV_ClientNumForClient(client_t *cl)
{
    return (int)(cl - svs.clients);
}

static inline __attribute__((always_inline)) void SV_CloseDownload(client_t *cl)
{
    cl->download = 0;
    cl->downloadName[0] = '\0';
}

#include "download_names_source.h"

static client_t *request(const char *name, int www, const char *base)
{
    client_t *cl = &svs.clients[2];
    int i;

    for (i = 0; i < 8; ++i)
        free(cl->downloadBlocks[i]);
    memset(cl, 0, sizeof(*cl));
    cl->rate = 25000;
    cl->snapshotMsec = 50;
    cl->wwwOk = www;
    wwwDownloadDvar.current.enabled = www;
    baseUrlDvar.current.string = (char *)base;
    opened[0] = console[0] = lastString[0] = redirectURL[0] = '\0';
    redirects = 0;
    argument = name;
    SV_BeginDownload_f(cl);
    SV_WriteDownloadToClient(cl, NULL);
    if (redirectURL[0])
        ++redirects;
    return cl;
}

int main(void)
{
    static char longName[128], longBase[300], longListed[128];

    svs.clients = calloc(8, sizeof(client_t));
    allowDownloadDvar.current.enabled = 1;
    snprintf(longListed, sizeof(longListed), "main/%s", "coastal_long_named_custom_map_pack_for_testing_names_v12");
    snprintf(longName, sizeof(longName), "%s.iwd", longListed);
    static char list[512];
    snprintf(list, sizeof(list), "main/zzz_mp_toujane_v2 main/zpam333 main/zpam_maps_v3 %s", longListed);
    referenced = list;

    /* A name that fits is sent as before. */
    request("main/zzz_mp_toujane_v2.iwd", 0, "");
    CHECK(!strcmp(opened, "main/zzz_mp_toujane_v2.iwd") && !lastString[0]);

    /* 64 bytes and more: refused with a reason, never looked up cut short. */
    CHECK(strlen(longName) >= 64);
    request(longName, 0, "");
    CHECK(!opened[0]);
    CHECK(strstr(lastString, "too long") != NULL);
    CHECK(strstr(console, "longer than 63 characters") != NULL);
    /* The next request of the same client is not affected. */
    request("main/zzz_mp_toujane_v2.iwd", 0, "");
    CHECK(!strcmp(opened, "main/zzz_mp_toujane_v2.iwd") && !lastString[0]);

    /* A web address that would be cut short: the server sends the file. */
    memset(longBase, 'a', sizeof(longBase) - 1);
    memcpy(longBase, "http://", 7);
    longBase[230] = '\0';
    request("main/zzz_mp_toujane_v2.iwd", 1, longBase);
    CHECK(redirects == 0);
    CHECK(!strcmp(opened, "main/zzz_mp_toujane_v2.iwd"));
    CHECK(strstr(console, "longer than 255 characters") != NULL);
    request("main/zzz_mp_toujane_v2.iwd", 1, "http://127.0.0.1:8080/files/");
    CHECK(redirects == 1 && !strcmp(redirectURL, "http://127.0.0.1:8080/files/main/zzz_mp_toujane_v2.iwd"));

    /* Downloads switched off. */
    allowDownloadDvar.current.enabled = 0;
    request("main/zzz_mp_toujane_v2.iwd", 1, "http://127.0.0.1:8080/zpam");
#if defined(HARDENING_CODX)
    CHECK(redirects == 0);
    CHECK(!strncmp(lastString, "EXE_AUTODL_SERVERDISABLED", 25));
    request("main/zpam333.iwd", 1, "http://127.0.0.1:8080/zpam");
    CHECK(redirects == 1);
    request("main/zpam_maps_v3.iwd", 1, "http://127.0.0.1:8080/zpam");
    CHECK(redirects == 1);
#else
    CHECK(redirects == 1);
#endif
    allowDownloadDvar.current.enabled = 1;

    if (failures) {
        fprintf(stderr, "%d checks failed\n", failures);
        return 1;
    }
    return 0;
}
