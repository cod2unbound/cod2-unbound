/* Headless, unarmed movement only. The client supplies its own services. */
#include "probe.h"
#include <stdarg.h>
bgs_t *bgs;
extern pmoveHandler_t pmoveHandlers[2];
void *imp_pmoveHandlers = pmoveHandlers;
int cod2_native_trace_enabled;
#include "movement_vars.inc"
static dvar_t vars[96];
static unsigned used;
static dvar_t *Next(void)
{
    if (used == sizeof(vars)/sizeof(*vars))
        abort();
    return &vars[used++];
}
const dvar_t *Dvar_RegisterFloat(const char *name, float value, float lo, float hi, unsigned flags)
{
    dvar_t *v = Next();
    v->current.value = value;
    return v;
}
const dvar_t *Dvar_RegisterInt(const char *name, int value, int lo, int hi, unsigned flags)
{
    dvar_t *v = Next();
    v->current.integer = value;
    return v;
}
const dvar_t *Dvar_RegisterBool(const char *name, int value, unsigned flags)
{
    dvar_t *v = Next();
    v->current.enabled = value;
    return v;
}

void Com_DPrintf(const char *fmt, ...) {}
void CG_TraceCapsule(trace_t *tr, const float *a, const float *mi, const float *ma, const float *b, int n, int m) { abort(); }
void G_TraceCapsule(trace_t *tr, const float *a, const float *mi, const float *ma, const float *b, int n, int m) { abort(); }
int CG_PointContents(const float *p, int n, int m) { abort(); }
int SV_PointContents(const float *p, int n, int m) { abort(); }
void G_PlayerEvent(int n, int event) { abort(); }
WeaponDef *BG_GetWeaponDef(int n) { abort(); }
void BG_AnimUpdatePlayerStateConditions(pmove_t *pm) {}
int BG_AnimScriptEvent(playerState_t *ps, scriptAnimEventTypes_t event, int cont, int force) { return 0; }
int BG_AnimScriptAnimation(playerState_t *ps, aistateEnum_t state, scriptAnimMoveTypes_t move, int cont) { return 0; }
void BG_UpdateConditionValue(int n, int c, int v, int bits) {}
int BG_PlayAnim(playerState_t *ps, int n, animBodyPart_t body, int t, int timer, int cont, int force) { return 0; }
void PM_AdjustAimSpreadScale(pmove_t *pm, pml_t *l) {}
void PM_UpdateAimDownSightFlag(pmove_t *pm, pml_t *l) {}
void PM_UpdateAimDownSightLerp(pmove_t *pm, pml_t *l) {}
void PM_Weapon(pmove_t *pm, pml_t *l) {}
void PM_ResetWeaponState(playerState_t *ps) {}
void PM_ExitAimDownSight(playerState_t *ps) {}
int PM_WeaponAmmoAvailable(playerState_t *ps) { return 0; }
int PM_InteruptWeaponWithProneMove(playerState_t *ps) { return 0; }
static void MissingClip(void)
{
    fprintf(stderr, "Mantle requires animation data\n");
    exit(3);
}
int XAnimGetLengthMsec(const XAnim *a, unsigned i) { MissingClip(); return 0; }
void XAnimGetAbsDelta(const XAnim *a, unsigned i, float *r, float *d, float t) { MissingClip(); }
