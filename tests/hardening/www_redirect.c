/* A server's web redirect (CL_ParseWWWDownload, src/PC/client_mp/cl_parse_mp.c):
 * - The request to fetch a file from a web page outside the game (flag 2):
 *   the original opened whatever address the server sent with the system's
 *   handler and quit the game. Now nothing is opened and the game does not
 *   quit; the player is shown the address.
 * - An address or a file name too long for the client's fields is refused
 *   (answered "ack" then "fail", so the server sends the file itself), never
 *   fetched or installed under a name cut short.
 * - An ordinary redirect starts the download as before. */
#include "common_types.h"
#include "imports.h"
#include "PC/qcommon/net_hardening.h"
#include "www_download.h"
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

struct clientStatic_t cls;
static LegacyHacks legacyStorage;
LegacyHacks *legacyHacks = &legacyStorage;
static LegacyHacks *legacyPointer = &legacyStorage;
byte **download_ui_ptr = (byte **)&legacyPointer;
static dvar_t developerDvar;
const dvar_t *com_developer = &developerDvar;

static char wwwRemoteName[64];
static struct {
    char server[sizeof(cls.servername)];
    char file[sizeof(cls.originalDownloadName)];
    int started;
    int pending;
} wwwRetry;

static const char *sentAddress;
static int sentFlags;
static int opened, quits, begun, errors, acks, fails, bbl8rs;
static char begunAddress[1024], lastError[1024];

char *MSG_ReadString(msg_t *msg) { (void)msg; return (char *)sentAddress; }
int MSG_ReadLong(msg_t *msg)
{
    static int which;
    (void)msg;
    return (which++ & 1) ? sentFlags : 600000;
}
void Sys_OpenURL(const char *url, int activate) { (void)url; (void)activate; ++opened; }
void Cbuf_ExecuteText(int when, const char *text) { (void)when; if (strstr(text, "quit")) ++quits; }
void CL_AddReliableCommand(const char *command)
{
    if (!strcmp(command, "wwwdl ack")) ++acks;
    else if (!strcmp(command, "wwwdl fail")) ++fails;
    else if (!strcmp(command, "wwwdl bbl8r")) ++bbl8rs;
}
void DL_CancelDownload(void) {}
int DL_BeginDownload(const char *local, const char *remote, int debug)
{
    (void)local;
    (void)debug;
    snprintf(begunAddress, sizeof(begunAddress), "%s", remote);
    ++begun;
    return 1;
}
const char *DL_FailureReason(void) { return ""; }
void Com_Printf(const char *fmt, ...) { (void)fmt; }
void Com_DPrintf(const char *fmt, ...) { (void)fmt; }
void Com_Error(int code, const char *fmt, ...)
{
    va_list ap;
    (void)code;
    va_start(ap, fmt);
    vsnprintf(lastError, sizeof(lastError), fmt, ap);
    va_end(ap);
    ++errors;
}
void I_strncpyz(char *dest, const char *src, int destsize) { snprintf(dest, (size_t)destsize, "%s", src); }
char *Dvar_GetString(const char *name) { (void)name; return "/game/home"; }
void FS_BuildOSPath(const char *base, const char *game, const char *qpath, char *ospath)
{
    snprintf(ospath, 256, "%s/%s%s/", base, game, qpath);
}

#include "www_redirect_source.h"

static void redirect(const char *local, const char *address, int flags)
{
    msg_t msg;
    memset(&msg, 0, sizeof(msg));
    memset(&cls, 0, sizeof(cls));
    snprintf(cls.downloadName, sizeof(cls.downloadName), "%s", local);
    snprintf(cls.downloadTempName, sizeof(cls.downloadTempName), "%s.tmp", local);
    snprintf(legacyStorage.cl_downloadName, sizeof(legacyStorage.cl_downloadName), "%s", local);
    sentAddress = address;
    sentFlags = flags;
    opened = quits = begun = errors = acks = fails = bbl8rs = 0;
    begunAddress[0] = lastError[0] = '\0';
    CL_ParseWWWDownload(&msg);
}

int main(void)
{
    static char longAddress[400], longLocal[128];

    /* An ordinary redirect. */
    redirect("main/zz_custom.iwd", "http://127.0.0.1:8080/main/zz_custom.iwd", 0);
    CHECK(begun == 1 && acks == 1 && !fails && !opened && !quits);
    CHECK(!strcmp(begunAddress, "http://127.0.0.1:8080/main/zz_custom.iwd"));

    /* Fetch it from a web page outside the game: nothing opens, no quit. */
    redirect("main/zz_custom.iwd", "http://127.0.0.1:8080/get-the-map.html", 2);
    CHECK(opened == 0 && quits == 0 && begun == 0);
    CHECK(errors == 1 && strstr(lastError, "http://127.0.0.1:8080/get-the-map.html") != NULL);
    redirect("main/zz_custom.iwd", "file:///Applications/Calculator.app", 2);
    CHECK(opened == 0 && quits == 0 && begun == 0);
    CHECK(errors == 1 && strstr(lastError, "file:") == NULL);

    /* An address longer than the client keeps. */
    memset(longAddress, 'a', sizeof(longAddress) - 1);
    memcpy(longAddress, "http://127.0.0.1/", 17);
    redirect("main/zz_custom.iwd", longAddress, 0);
    CHECK(begun == 0 && acks == 1 && fails == 1);

    /* A local name longer than the client keeps for installing. */
    snprintf(longLocal, sizeof(longLocal), "main/%s.a1b2c3d4.iwd",
             "coastal_long_named_custom_map_pack_for_tests_v1");
    CHECK(strlen(longLocal) >= sizeof(cls.originalDownloadName));
    redirect(longLocal, "http://127.0.0.1:8080/main/short.iwd", 0);
    CHECK(begun == 0 && acks == 1 && fails == 1);

    if (failures) {
        fprintf(stderr, "%d checks failed\n", failures);
        return 1;
    }
    return 0;
}
