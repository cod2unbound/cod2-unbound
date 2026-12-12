/* Compare the ordinary icon path independently of later spectator overlays. */
#include "../../src/PC/cgame_mp/cg_players_mp.c"
#include <assert.h>
#include <stdio.h>

cg_t cgArray[1];
scr_const_t scr_const;
static dvar_t minimum, iconScaleVar, iconOffsetVar, other;
const dvar_t *cg_headIconMinScreenRadius = &minimum;
static int draws, flags;
static float z, radius, screen;

const dvar_t *Dvar_RegisterFloat(const char *name, float value, float low, float high, unsigned short attrs)
{
    dvar_t *var = &other;
    if (!strcmp(name, "cg_headIconScale")) {
        assert(value == 1 && low == 0 && high == 10);
        var = &iconScaleVar;
    } else if (!strcmp(name, "cg_headOffset")) {
        assert(value == 0 && low == -64 && high == 128);
        var = &iconOffsetVar;
    }
    var->current.value = value;
    return var;
}
const dvar_t *Dvar_RegisterInt(const char *name, int v, int lo, int hi, unsigned short attrs) { return &other; }
const dvar_t *Dvar_RegisterBool(const char *name, unsigned char v, unsigned short attrs) { return &other; }
const dvar_t *Dvar_RegisterString(const char *name, const char *v, unsigned short attrs) { return &other; }

struct DObj_s *Com_GetClientDObj(int client, int local) { return NULL; }
qboolean CG_DObjGetWorldTagPos(const centity_t *ent, struct DObj_s *obj, unsigned int tag, float *origin)
{
    return 0;
}
void CL_DrawSprite(MaterialHandle m, const byte *rgba, const float *origin, float r, float min, int f)
{
    ++draws;
    z = origin[2];
    radius = r;
    screen = min;
    flags = f;
}

int main(void)
{
    static snapshot_t snap;
    static centity_t actor;
    cg->nextSnap = &snap;
    minimum.current.value = .02f;
#if COD2_CODX
    CG_Cod2xSpectatorInit();
    assert(iconScaleVar.current.value == 1 && iconOffsetVar.current.value == 0);
#endif
    CG_PlayerFloatSprite(&actor, NULL, 6, 3, 0);
    assert(draws == 1 && z == 85 && radius == 16 && screen == .02f && flags == 0);
    iconScaleVar.current.value = 2;
    iconOffsetVar.current.value = -7.5f;
    CG_PlayerFloatSprite(&actor, NULL, 6, 3, 1);
    assert(draws == 2 && flags == 0x3000);
#if COD2_CODX
    assert(z == 78 && radius == 32 * .0043f && screen == .04f);
#else
    assert(z == 85 && radius == 16 * .0043f && screen == .02f);
#endif
    iconScaleVar.current.value = 0;
    CG_PlayerFloatSprite(&actor, NULL, 6, 3, 0);
#if COD2_CODX
    assert(draws == 2);
#else
    assert(draws == 3);
#endif
    printf("PASS head icons: z %g radius %g minimum %g draws %d\n", z, radius, screen, draws);
}
