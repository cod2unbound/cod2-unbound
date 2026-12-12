/* Included by src/PC/qcommon/cod2x_features.c in the browser build (COD2_HOSTED). */
#include "PC/qcommon/cod2x.h"
static const dvar_t *printDoubleColors;

int Cod2x_PrintDoubleColors(void)
{
    return COD2X_REVISION >= 7 || !printDoubleColors || printDoubleColors->current.enabled;
}

/* The retail confirmation opens the same release page as the native client.
 * Keep the game available when the player returns from the new tab. */
void Cod2x_UpdateConfirmed(void)
{
#if COD2_IS_PATCH_13
    extern void Cbuf_ExecuteText(int, const char *);
#if !defined(COD2_ENGINE_ONLY)
    extern void Sys_OpenURL(const char *, int);
    Sys_OpenURL("https://github.com/cod2unbound/cod2-unbound/releases", 1);
#endif
    Cbuf_ExecuteText(2, "closemenu auconfirm\n");
#endif
}
