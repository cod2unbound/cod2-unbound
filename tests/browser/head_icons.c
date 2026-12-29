/* Compare the ordinary icon path independently of later spectator overlays. */
#include "../../src/PC/cgame_mp/cg_players_mp.c"
#include <assert.h>
#include <stdio.h>

cg_t cgArray[1];
int CG_DemoCameraAtIcon(const float origin[3]) { return 0; }
scr_const_t scr_const;
unsigned char cgsArray[sizeof(cgs_t)] __attribute__((aligned(16)));
static Material icon;
static dvar_t iconSize, fixedSize;
static const dvar_t *sizeVar = &iconSize, *fixedVar = &fixedSize;
void *imp_cg_scriptIconSize = &sizeVar, *imp_cg_constantSizeHeadIcons = &fixedVar;
void *imp_cg_youInKillCamSize = &sizeVar, *imp_cg_connectionIconSize = &sizeVar;
void *imp_cg_voiceIconSize = &sizeVar;

const char *CL_GetConfigString(int index)
{
    assert(index == 32);
    return "marker";
}
MaterialHandle CL_RegisterMaterial(const char *name, int flags)
{
    assert(!strcmp(name, "marker") && flags == 7);
    return &icon;
}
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
    assert(m == &icon);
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
    actor.nextState.number = 63;
    actor.nextState.eventParm = 12;
    cg->time = 100;
    CG_Cod2xHeadEvent(&actor, 0xa5);
    assert(CG_Cod2xHeadOffhand(63) == 12 && !CG_Cod2xHeadOffhand(0));
    cg->time = 5099;
    assert(CG_Cod2xHeadOffhand(63) == 12);
    cg->time++;
    assert(!CG_Cod2xHeadOffhand(63));
    CG_Cod2xHeadEvent(&actor, 0xa5);
    actor.nextState.number = 64;
    CG_Cod2xHeadEvent(&actor, 0xa6);
    assert(CG_Cod2xHeadOffhand(63) == 12 && !CG_Cod2xHeadOffhand(64));
    actor.nextState.number = 63;
    CG_Cod2xHeadEvent(&actor, 0xa6);
    assert(!CG_Cod2xHeadOffhand(63));
    assert(iconScaleVar.current.value == 1 && iconOffsetVar.current.value == 0);
#endif
    /* The viewer and the other player must both have valid team records. */
    snap.ps.clientNum = 0;
    actor.nextState.number = actor.nextState.clientNum = 1;
    actor.nextState.iHeadIcon = 2;
    actor.nextState.iHeadIconTeam = 2;
    iconSize.current.value = 6;
    cg->bgs.clientinfo[0].team = 1;
    cg->bgs.clientinfo[1].team = 2;
    cg->bgs.clientinfo[1].infoValid = 1;
    CG_PlayerSprites(&actor);
    assert(draws == 0);
    cg->bgs.clientinfo[0].infoValid = 1;
    CG_PlayerSprites(&actor);
    assert(draws == 0);
    cg->bgs.clientinfo[0].team = 3;
    CG_PlayerSprites(&actor);
    assert(draws == 1 && z == 82 && radius == 16 && screen == .02f && flags == 0);
    cg->bgs.clientinfo[1].infoValid = 0;
    CG_PlayerSprites(&actor);
    assert(draws == 1);
    cg->bgs.clientinfo[1].infoValid = 1;
    cg->bgs.clientinfo[0].team = 2;
    fixedSize.current.enabled = 1;
    iconScaleVar.current.value = 2;
    iconOffsetVar.current.value = -7.5f;
    CG_PlayerSprites(&actor);
    assert(draws == 2 && flags == 0x3000);
#if COD2_CODX
    assert(z == 75 && radius == 32 * .0043f && screen == .04f);
#else
    assert(z == 82 && radius == 16 * .0043f && screen == .02f);
#endif
    iconScaleVar.current.value = 0;
    CG_PlayerSprites(&actor);
#if COD2_CODX
    assert(draws == 2);
#else
    assert(draws == 3);
#endif
    printf("PASS head icons: z %g radius %g minimum %g draws %d\n", z, radius, screen, draws);
}
