/* Included by src/PC/qcommon/common.c in the browser build (COD2_HOSTED). */
static char webSessionKey[21];

EMSCRIPTEN_KEEPALIVE void cod2_forget_player_key(void)
{
    memset(webSessionKey, 0, sizeof(webSessionKey));
    memset(cl_cdkey, ' ', 16);
    cl_cdkey[16] = 0;
    memset(cl_cdkeychecksum, 0, sizeof(cl_cdkeychecksum));
    extern void Dvar_SetStringByName(const char *, const char *);
    const char *fields[] = {"cdkey1", "cdkey2", "cdkey3", "cdkey4", "cdkey5"};
    for (unsigned i = 0; i < 5; ++i)
        Dvar_SetStringByName(fields[i], "");
}

EMSCRIPTEN_KEEPALIVE int cod2_set_session_key(const char *key)
{
    extern qboolean CL_CDKeyValidate(const char *, const char *);
    if (strlen(key) != 20 || !CL_CDKeyValidate(key, key + 16))
        return 0;
    memcpy(webSessionKey, key, sizeof(webSessionKey));
    return 1;
}
