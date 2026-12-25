/* Included by src/PC/server_mp/sv_client_mp.c in the browser build (COD2_HOSTED). */
#if defined(COD2_CODX) && COD2_CODX
/* The cl_hwid2 a player joined with. The relay checked that one. A page can send
 * other settings later, and a mod's getHWID() must not take those for the player. */
static char webJoinIds[64][33];
const char *SV_Cod2xClientHwid(int clientNum)
{
    return SV_Cod2xClientIdentity(clientNum) ? webJoinIds[clientNum] : "";
}
#endif
