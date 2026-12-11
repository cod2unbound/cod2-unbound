/* Included by src/PC/qcommon/cod2x_features.c in the browser build (COD2_HOSTED). */
#include "PC/qcommon/cod2x.h"
static const dvar_t *printDoubleColors;

int Cod2x_PrintDoubleColors(void)
{
    return COD2X_REVISION >= 7 || !printDoubleColors || printDoubleColors->current.enabled;
}
