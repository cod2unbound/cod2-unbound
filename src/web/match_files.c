/* The relay passes a match's own maps and mods on, many times faster than the game sends them. A player who lacks one is
 * sent there, as other servers send players to a web host. Whatever fails there, the game's own way is next. */
#include "common_types.h"
#include "imports.h"
#include "cod2_feature_config.h"
#include "PC/qcommon/net_hardening.h"
#include <string.h>

extern void Com_Printf(const char *format, ...);
extern int Com_sprintf(char *dest, int size, const char *format, ...);
extern void FS_FCloseFile(fileHandle_t file);
extern void MSG_WriteByte(msg_t *msg, int value);
extern void MSG_WriteShort(msg_t *msg, int value);
extern void MSG_WriteLong(msg_t *msg, int value);
extern void MSG_WriteString(msg_t *msg, const char *text);
extern Bool Dvar_GetBool(const char *name);
extern const char *Dvar_GetString(const char *name);
/* The engine's own function under another name (src/web/seams/sv_client_mp/01.inc). */
extern void SV_SendDownloadToClient(client_t *cl, msg_t *msg);
extern const char *Web_MatchFilesAddress(const char *filename, int hostNamesOne);
extern int Web_OpenServerDownload(const char *filename, fileHandle_t *fp);

/* Whether the host's settings send players somewhere else for this file. A server with zPAM names zPAM's site, which has
 * only zPAM's own packs. */
static int Web_HostNamesSite(const char *filename)
{
    const char *site = Dvar_GetString("sv_wwwBaseURL");
    if (!Dvar_GetBool("sv_wwwDownload"))
        return 0;
#if defined(COD2_CODX) && COD2_CODX
    extern int Web_ZpamHasFile(const char *filename);
    if (strstr(site, "cod2x.me/zpam"))
        return Web_ZpamHasFile(filename);
#endif
    return *site != 0;
}

/* What SV_WWWRedirectClient does with sv_wwwBaseURL. */
static int Web_RedirectToRelay(client_t *cl, msg_t *msg)
{
    const char *address;
    fileHandle_t file;
    int size;
    if (!cl->wwwOk || cl->wwwFallback || !NetHardening_ValidDownloadName(cl->downloadName, 1) ||
        !NetHardening_ReferencedIwd(cl->downloadName, Dvar_GetString("sv_referencedIwdNames")) ||
        !(address = Web_MatchFilesAddress(cl->downloadName, Web_HostNamesSite(cl->downloadName))) ||
        strlen(address) + 1 + strlen(cl->downloadName) >= sizeof(cl->downloadURL))
        return 0;
    size = Web_OpenServerDownload(cl->downloadName, &file);
    if (size <= 0)
        return 0;
    FS_FCloseFile(file);
    Com_sprintf(cl->downloadURL, sizeof(cl->downloadURL), "%s/%s", address, cl->downloadName);
    /* The address is only for the players of this match, so the log keeps the name alone. */
    Com_Printf("Sending client '%s' to the site for %s\n", cl->name, cl->downloadName);
    cl->downloadingWWW = 1;
    MSG_WriteByte(msg, 5);
    MSG_WriteShort(msg, -1);
    MSG_WriteString(msg, cl->downloadURL);
    MSG_WriteLong(msg, size);
    MSG_WriteLong(msg, 0);
    cl->downloadName[0] = '\0';
    return 1;
}

void SV_WriteDownloadToClient(client_t *cl, msg_t *msg)
{
    int begins = cl->downloadName[0] && !cl->clientDownloadingWWW && !cl->download;
    if (begins && Web_RedirectToRelay(cl, msg))
        return;
    SV_SendDownloadToClient(cl, msg);
    /* Without web downloads in the settings the engine doesn't look at this. The next file has its own chance. */
    if (begins && !Dvar_GetBool("sv_wwwDownload"))
        cl->wwwFallback = 0;
}
