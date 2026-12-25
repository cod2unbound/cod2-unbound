/* Included by src/PC/server_mp/sv_client_mp.c in the browser build (COD2_HOSTED). */
#include "web/dvar_register.h"
/* What a player downloads comes from the server's own folder (src/web/hosted_server.c). */
#define FS_SV_FOpenFileRead Web_OpenServerDownload
/* Whether this is a player in another browser (src/web/host_main_loop.c). */
extern int Web_FromMatchAddress(netadr_t from);
/* Where the relay has a file of this match (src/web/hosted_server.c). Set while a player is sent there. */
extern const char *Web_MatchFilesAddress(const char *filename, int hostNamesOne);
static const char *webFilesAddress;
/* The settings of a server with zPAM name zPAM's site, which has only zPAM's packs. */
static int WebHostNamesSite(const char *filename)
{
    extern const char *Dvar_GetString(const char *dvarName);
    const char *site = Dvar_GetString("sv_wwwBaseURL");
#if defined(COD2_CODX) && COD2_CODX
    extern int SV_Cod2xZpamManagedDownload(const char *name);
    if (strstr(site, "cod2x.me/zpam"))
        return SV_Cod2xZpamManagedDownload(filename);
#endif
    return *site != 0;
}
