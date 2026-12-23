/* Included by src/PC/qcommon/cod2x_runtime.c in the browser build (COD2_HOSTED). */
int Cod2x_FeaturesDemo(void)
{
    return cod2x_demo;
}

#if COD2_HOSTED
#include "web/cod2x_player_identity.h"
static const dvar_t *webShortIdentity;

/* The value for the next connection. A local relay's identity helper sets a fixed
 * one before the game starts; otherwise it follows the player key, which may have
 * changed since the last connection. The key and the value are never printed. */
static void Cod2x_WebIdentity(void)
{
    extern char cl_cdkey[52];
    int shortId = 0;
    if (!Cod2x_ReadMachineHwid(cod2x_hwid))
        Cod2x_WebPlayerIdentity(cl_cdkey, cod2x_hwid, &shortId);
    if (!webShortIdentity)
        webShortIdentity = Dvar_RegisterInt("cl_hwid", 0, (int)0x80000000u, 0x7fffffff, 0x12);
    Dvar_SetInt(webShortIdentity, shortId);
}
#endif
