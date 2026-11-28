/* SV_WriteDownloadToClient (src/PC/server_mp/sv_client_mp.c) opens and sends
 * only an IWD the server lists in sv_referencedIwdNames. Before the fix it
 * opened whatever name a client sent: the server's own config, "../" paths,
 * server-only "_svr_" IWDs and the stock IWDs. A real client's request for a
 * listed map or mod IWD runs exactly as before. */
#include "common_types.h"
#include "imports.h"
#include "PC/qcommon/net_hardening.h"
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>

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
static dvar_t allowDownloadDvar, pureDvar, maxRateDvar, wwwDownloadDvar;
static const dvar_t *allowDownloadPtr = &allowDownloadDvar;
static const dvar_t *purePtr = &pureDvar;
static const dvar_t *maxRatePtr = &maxRateDvar;
void *imp_sv_allowDownload = &allowDownloadPtr;
void *imp_sv_pure = &purePtr;
void *imp_sv_maxRate = &maxRatePtr;
const dvar_t *sv_wwwDownload = &wwwDownloadDvar;

static const char *referenced;
static char opened[256];
static char lastString[1024];
static char iwdQuery[256];
static int redirects;
static int dataBlocks;

void Com_Printf(const char *fmt, ...) { (void)fmt; }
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
void I_strncpyz(char *dest, const char *src, int destsize)
{
    snprintf(dest, (size_t)destsize, "%s", src);
}
const char *Dvar_GetString(const char *name)
{
    CHECK(strcmp(name, "sv_referencedIwdNames") == 0);
    return referenced;
}
void Dvar_SetInt(const dvar_t *dvar, int value) { ((dvar_t *)dvar)->current.integer = value; }

/* The stock check as FS_iwIwd makes it: the name without ".iwd". */
qboolean FS_iwIwd(char *iwd, char *base)
{
    int i;
    char stock[64];

    snprintf(iwdQuery, sizeof(iwdQuery), "%s", iwd);
    if (strstr(iwd, "localized_") && strstr(iwd, "_iw"))
        return 1;
    for (i = 0; i < 25; ++i) {
        snprintf(stock, sizeof(stock), "%s/iw_%02d", base, i);
        if (!strcmp(iwd, stock))
            return 1;
    }
    return 0;
}
int FS_SV_FOpenFileRead(const char *filename, fileHandle_t *fp)
{
    snprintf(opened, sizeof(opened), "%s", filename);
    *fp = 7;
    return 5000;
}
int FS_Read(void *buffer, int len, fileHandle_t f)
{
    CHECK(f == 7);
    memset(buffer, 'd', (size_t)len);
    return len;
}
void *Z_MallocInternal(int size) { return calloc(1, (size_t)size); }
qboolean SV_WWWRedirectClient(client_t *cl, msg_t *msg)
{
    (void)cl;
    (void)msg;
    ++redirects;
    return 1;
}
void MSG_WriteByte(msg_t *msg, int c) { (void)msg; (void)c; }
void MSG_WriteShort(msg_t *msg, int c) { (void)msg; (void)c; }
void MSG_WriteLong(msg_t *msg, int c) { (void)msg; (void)c; }
void MSG_WriteString(msg_t *msg, const char *s)
{
    (void)msg;
    snprintf(lastString, sizeof(lastString), "%s", s);
}
void MSG_WriteData(msg_t *buf, const void *data, int length)
{
    (void)buf;
    (void)data;
    (void)length;
    ++dataBlocks;
}

static inline int SV_ClientNumForClient(client_t *cl)
{
    return (int)(cl - svs.clients);
}

#include "download_source.h"

static client_t *request(const char *name, int www)
{
    client_t *cl = &svs.clients[3];
    int i;

    for (i = 0; i < 8; ++i)
        free(cl->downloadBlocks[i]);
    memset(cl, 0, sizeof(*cl));
    snprintf(cl->downloadName, sizeof(cl->downloadName), "%s", name);
    cl->rate = 25000;
    cl->snapshotMsec = 50;
#if COD2_IS_PATCH_13
    cl->wwwOk = www;
    wwwDownloadDvar.current.enabled = www;
#else
    (void)www;
#endif
    opened[0] = lastString[0] = iwdQuery[0] = '\0';
    redirects = dataBlocks = 0;
    SV_WriteDownloadToClient(cl, NULL);
    return cl;
}

static void expect_refused_www(const char *name, const char *error, int www)
{
    client_t *cl = request(name, 0);

    if (opened[0]) {
        fprintf(stderr, "\"%s\" opened \"%s\"\n", name, opened);
        ++failures;
    }
    CHECK(strncmp(lastString, error, strlen(error)) == 0);
    CHECK(cl->downloadName[0] == '\0');
    if (www) {
        request(name, 1);
        CHECK(redirects == 0 && !opened[0]);
    }
}

static void expect_refused(const char *name, const char *error)
{
    expect_refused_www(name, error, 1);
}

int main(void)
{
    client_t *cl;

    svs.clients = calloc(8, sizeof(client_t));
    allowDownloadDvar.current.enabled = 1;
    referenced = "main/iw_00 main/iw_01 main/localized_english_iw00 main/zzz_mp_toujane_v2 "
                 "mods/pam/zz_pam206 main/zz_svr_admin";

    /* A real client's requests. */
    cl = request("main/zzz_mp_toujane_v2.iwd", 0);
    CHECK(strcmp(opened, "main/zzz_mp_toujane_v2.iwd") == 0);
    CHECK(cl->download == 7 && cl->downloadSize == 5000 && dataBlocks > 0);
    CHECK(lastString[0] == '\0');
    cl = request("mods/pam/zz_pam206.iwd", 0);
    CHECK(strcmp(opened, "mods/pam/zz_pam206.iwd") == 0 && cl->download == 7);
#if COD2_IS_PATCH_13
    request("main/zzz_mp_toujane_v2.iwd", 1);
    CHECK(redirects == 1 && !opened[0]);
#endif

    /* Downloads switched off still answer as before. */
    allowDownloadDvar.current.enabled = 0;
    request("main/zzz_mp_toujane_v2.iwd", 0);
    CHECK(!opened[0] && strncmp(lastString, "EXE_AUTODL_SERVERDISABLED", 25) == 0);
    allowDownloadDvar.current.enabled = 1;

    /* Names a 1.3 client never sends. */
    expect_refused("main/config_mp_server.cfg", "EXE_AUTODL_FILENOTONSERVER");
    expect_refused("main/server.cfg", "EXE_AUTODL_FILENOTONSERVER");
    expect_refused("../../etc/hosts.iwd", "EXE_AUTODL_FILENOTONSERVER");
    expect_refused("main/../main/zzz_mp_toujane_v2.iwd", "EXE_AUTODL_FILENOTONSERVER");
    expect_refused("main/unlisted.iwd", "EXE_AUTODL_FILENOTONSERVER");
    expect_refused("main/zz_svr_admin.iwd", "EXE_AUTODL_FILENOTONSERVER");
    expect_refused("main/zzz_mp_toujane_v2", "EXE_AUTODL_FILENOTONSERVER");
    expect_refused("C:/Windows/win.ini", "EXE_AUTODL_FILENOTONSERVER");
    /* Stock IWDs are listed, and the original's own check now sees them. A
       web redirect for them still goes to the host's own web site first, as
       in the original. */
    expect_refused_www("main/iw_00.iwd", "EXE_CANTAUTODLGAME", 0);
    CHECK(strcmp(iwdQuery, "main/iw_00") == 0);
    expect_refused_www("main/localized_english_iw00.iwd", "EXE_CANTAUTODLGAME", 0);

    if (failures) {
        fprintf(stderr, "%d checks failed\n", failures);
        return 1;
    }
    return 0;
}
