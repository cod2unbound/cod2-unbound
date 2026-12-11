/* Included by src/PC/universal/dvar.c in the browser build (COD2_HOSTED). */
static int Dvar_IsPlayerKeyField(const char *name)
{
    extern int I_strnicmp(const char *, const char *, int);
    return !I_stricmp(name, "cl_cdkey") ||
        (!I_strnicmp(name, "cdkey", 5) && name[5] >= '1' && name[5] <= '5' && !name[6]);
}
