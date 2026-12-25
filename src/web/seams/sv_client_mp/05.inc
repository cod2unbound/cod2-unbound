/* Included by src/PC/server_mp/sv_client_mp.c in the browser build (COD2_HOSTED). */
#if defined(COD2_CODX) && COD2_CODX
    I_strncpyz(webJoinIds[clientNum], Info_ValueForKey(client->userinfo, "cl_hwid2"), sizeof(webJoinIds[0]));
#endif
