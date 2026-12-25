/* Included by src/PC/server_mp/sv_client_mp.c in the browser build (COD2_HOSTED). */
#include "web/dvar_register.h"
/* What a player downloads comes from the server's own folder (src/web/hosted_server.c). */
#define FS_SV_FOpenFileRead Web_OpenServerDownload
/* Whether this is a player in another browser (src/web/host_main_loop.c). */
extern int Web_FromMatchAddress(netadr_t from);
/* A player who lacks a file of this match is sent to the relay for it first (src/web/match_files.c). */
#define SV_WriteDownloadToClient SV_SendDownloadToClient
