#include "common_types.h"
#include "bytematch.h"
#include <assert.h>

/* The wasm32 config table stores literal byte offsets for these two fields. */
_Static_assert(offsetof(WeaponDef, iAdsTransInTime) == 0x2c0, "zoom-in field");
_Static_assert(offsetof(WeaponDef, iAdsTransOutTime) == 0x2c4, "zoom-out field");

static void finish(WeaponDef *weapDef)
{
#include "zoom_fields.inc"
}

int main(void)
{
    WeaponDef def = {0};
    def.iAdsTransInTime = 250;
    def.iAdsTransOutTime = 400;
    finish(&def);
    assert(def.fOOPosAnimLength[0] == 1.0f / 250.0f);
    assert(def.fOOPosAnimLength[1] == 1.0f / 400.0f);

    def.iAdsTransInTime = 0;
    def.iAdsTransOutTime = -1;
    finish(&def);
    assert(def.fOOPosAnimLength[0] == 1.0f / 300.0f);
    assert(def.fOOPosAnimLength[1] == 1.0f / 500.0f);
    puts("PASS zoom transition timing and defaults");
    return 0;
}
