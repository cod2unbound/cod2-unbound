#if defined(COD2_X64) || defined(__EMSCRIPTEN__)
#include "com_random.h"
#endif
#include "PC/qcommon/port_debug.h"
#include "common_types.h"
#if COD2_RECONCILED && defined(COD2_CODX) && COD2_CODX
#include "PC/qcommon/cod2x_features.h"
extern void CL_AddDebugLine(const vec_t *, const vec_t *, const vec_t *, qboolean, int, qboolean);
#endif
#include "imports.h"
#include "headers/PC/cgame_mp/cg_local.h"
#include "PC/client_mp/cl_demo_seek.h"

extern const dvar_t *cg_weaponCycleDelay;
extern const dvar_t *loc_warnings;
extern const dvar_t *loc_warningsAsErrors;

extern const dvar_t *cg_blood;
extern const dvar_t *cg_brass;
extern const dvar_t *cg_drawGun;
extern const dvar_t *cg_tracerChance;
extern const dvar_t *cg_tracerScale;
extern const dvar_t *cg_tracerScaleDistRange;
extern const dvar_t *cg_tracerScaleMinDist;
extern const dvar_t *cg_tracerSpeed;
extern const dvar_t *cg_tracerWidth;
extern const char *CL_GetConfigString(int index);
extern char *getenv(const char *name);
extern scr_const_t scr_const;

extern vec3_t ejectBrassCasingOrigin;
extern int removeMeWhenMPStopsCrashingInHere;
extern WeaponDef * BG_GetWeaponDef(int iWeapon);
extern void CG_SetWeaponDefToDefaultWeapon(int weaponNum);
extern void SCR_UpdateScreen(void);
extern XAnim *XAnimCreateAnims(const char *debugName, int size, Alloc_t Alloc);
extern void XAnimBlend(XAnim *anims, unsigned int animIndex, const char *name, unsigned int children, unsigned int num, unsigned int flags);
extern XAnimParts *XAnimPrecache(const char *name, Alloc_t Alloc);
extern void XAnimCreate(struct XAnim_s *anims, unsigned int animIndex, const char *name);
extern XAnimTree *XAnimCreateTree(XAnim *anims, Alloc_t Alloc);
extern void XAnimClearTreeGoalWeights(XAnimTree *tree, unsigned int animIndex, float blendTime);
#if COD2_RECONCILED && !defined(DEDICATED)
extern float XAnimGetTime(const XAnimTree *tree, unsigned int animIndex);
extern float XAnimGetWeight(const XAnimTree_s *tree, unsigned int animIndex);
#endif
extern int XAnimSetGoalWeight(XAnimTree *tree, unsigned int animIndex, float goalWeight, float goalTime, float rate, unsigned int notifyName, unsigned int notifyType, int bRestart);
extern void XAnimSetTime(XAnimTree *tree, unsigned int animIndex, float time);
extern Bool XAnimIsLooped(const XAnim *anims, unsigned int animIndex);
extern int XAnimGetLengthMsec(const XAnim *anims, unsigned int animIndex);
extern int XModelBad(const XModel *model);
extern struct DObj_s * Com_GetClientDObj(int handle, int localClientNum);
extern void DObjUpdateClientInfo(struct DObj_s *obj, float timescale);
extern void Com_Error(errorParm_t code, const char *fmt, ...);
extern void Com_Printf(const char *fmt, ...);
extern MaterialHandle CL_RegisterMaterial(const char *name, int imageTrack);
extern MaterialHandle CL_RegisterMaterialNoMip(const char *name, int imageTrack);
extern struct XModel *CL_RegisterModel(const char *name);
extern EffectTemplate * FX_RegisterEffect(const char *fileName);
extern snd_alias_list_t *Com_FindSoundAlias(const char *name);
extern const char *SEH_StringEd_GetString(const char *str);
extern void Com_ClientDObjCreate(DObjModel_s *dobjModels, int numModels, struct XAnimTree_s *tree, int handle);
extern int I_stricmp(const char *s1, const char *s2);
extern void I_strncpyz(char *dest, const char *src, int destsize);
extern int Com_sprintf(char *dest, int size, const char *fmt, ...);
extern void CL_RegisterHudMsgIconMaterial(const char *name);
extern qboolean CG_ScoreboardDisplayed(void);
extern void CG_ScrollScoreboardUp(void);
extern void CG_ScrollScoreboardDown(void);
extern const char *CG_Argv(int arg);
extern int BG_GetWeaponSlotForName(const char *pszSlotName);
extern void CG_MenuShowNotify(int menuToShow);
extern void CL_SetADS(int ads);
extern int atoi(const char *nptr);
extern int BG_GetWeaponIndexForName(const char *name, BG_RegisterWeapon regWeap);
extern qboolean CG_DObjGetWorldTagPos(const centity_t *cent, struct DObj_s *obj, unsigned int tagName, vec_t *pos);
extern const char *SL_ConvertToString(unsigned int stringValue);
extern void Com_DPrintf(const char *fmt, ...);
extern int BG_GetNumWeapons(void);
extern int BG_IsPlayerWeaponInSlot(const playerState_t *pPS, int iWeaponIndex, qboolean bAnyMode);
extern int BG_GetStackSlotForWeapon(const playerState_t *pPS, int iWeaponIndex, weapSlot_t preferedSlot);
extern Bool BG_DoesWeaponNeedSlot(int weapIndex);
extern int BG_WeaponAmmo(const playerState_t *ps, int weapon);
extern qboolean BG_IsPlayerWeaponAnAlt(int iWeaponIndex, int iAltIndex);
extern int FX_GetBoneIndex(const int entNum, unsigned int bone);
extern void FX_PlayEntityEffect(EffectTemplate *fx, const vec_t *org, vec3_t *axis, const FxBoltInfo *bolt);
extern void FX_PlayEffect(EffectTemplate *fx, const vec_t *org, const vec_t *fwd);
extern int strcmp(const char *s1, const char *s2);
extern struct XAnimTree_s *DObjGetTree(const struct DObj_s *obj);
extern void Com_SafeClientDObjFree(int handle);
extern int BG_GetViewmodelWeaponIndex(const playerState_t *ps);
extern Bool XAnimHasFinished(const struct XAnimTree_s *tree, unsigned int animIndex);
extern int BG_ClipForWeapon(int weapon);
extern const vec_t Vec3Normalize(vec_t *v);
extern const vec_t Vec3NormalizeTo(const vec_t *v, vec_t *out);
extern const vec_t Vec3Distance(const vec_t *v1, const vec_t *v2);
extern localEntity_t *CG_AllocLocalEntity(void);
#if !defined(COD2_X64)
extern int rand(void);
#endif
extern float sqrtf(float x);
extern int CG_PlaySoundAlias(int entitynum, const vec_t *origin, snd_alias_list_t *aliasList);
extern void CL_DefaultVertexFrames(int vertCount, GfxWorldVertex *verts);
extern void CL_AddPolyToScene(MaterialHandle mtlHandle, unsigned short lmapIndex,
                              unsigned short vertCount, const GfxWorldVertex *verts);
extern void BG_WeaponFireRecoil(const playerState_t *ps, vec_t *vGunSpeed, vec_t *kickAVel);
extern qboolean CG_DObjGetViewModelTagPos(struct DObj_s *obj, unsigned int tagName, vec_t *pos);
extern void BG_EvaluateTrajectory(const trajectory_t *tr, int atTime, vec_t *result);
extern void CG_CompassAddWeaponPingInfo(centity_t *cent, const vec_t *origin, int msec);
extern qboolean CL_DObjCreateSkelForBones(const struct DObj_s *obj, int *partBits, int localClientNum);
extern void DObjCalcAnim(const DObj *obj, int *partBits);
extern void DObjCalcSkel(const DObj *obj, int *partBits);
extern int DObjGetClientNotifyList(XAnimNotify **notifyList);
extern int CG_PlayClientSoundAlias(snd_alias_list_t *aliasList);
extern int stricmp(const char *s1, const char *s2);
extern void AxisCopy(vec3_t *in, vec3_t *out);
extern void AxisToAngles(vec3_t *axis, vec_t *angles);
extern void AnglesToAxis(const vec_t *angles, vec3_t *axis);
extern void MatrixMultiply(const float (*in1)[3], const float (*in2)[3], float (*out)[3]);
extern void AddLeanToPosition(vec_t *position, const float fViewYaw, const float fLeanFrac, const float fViewRoll, const float fLeanDist);
extern float DiffTrack(float tgt, float cur, float rate, float deltaTime);
extern int DObjGetBoneIndex(const DObj *obj, unsigned int boneName);
extern DObjAnimMat *DObjGetRotTransArray(const struct DObj_s *obj);
extern void MatrixTransformVector43(const float *in1, const float (*in2)[3], float *out);
extern GfxEntity *R_AddRefEntityToScene(const GfxEntity *refEnt, GfxModel sceneModel, const centity_t *cent);
extern void R_SkinGfxEntityDelayed(GfxEntity *ent);
extern void SND_SetChannelVolumes(int priority, const float *channelvolume, int fademsec);
extern void SND_DeactivateChannelVolumes(int priority, int fademsec);
extern qboolean CG_GetWeapReticleZoom(float *fZoom);
extern qboolean BG_IsAimDownSightWeapon(int iWeapon);
extern void BG_CalculateWeaponPosition_Sway(playerState_t *ps, vec_t *swayViewAngles, vec_t *swayOffset, vec_t *swayAngles, float ssSwayScale, int frametime);
extern void BG_CalculateWeaponAngles(weaponState_t *ws, vec_t *angles);
extern void *Hunk_AllocXAnimPrecache(int size);
extern void *Hunk_AllocXAnimClient(int size);
extern itemInfo_t cg_itemsArray[];
extern weaponInfo_t cg_weaponsArray[];
extern gitem_t bg_itemlist[];
static const int iSlotPreferenceOrder[2];
extern weapSlot_t (*s_barrelTags[4])[64];

COD2_ASSERT_FIELD(WeaponDef, szGunXModel,       0x0c);
COD2_ASSERT_FIELD(WeaponDef, weapSlot,          0x80);
COD2_ASSERT_FIELD(WeaponDef, bSlotStackable,    0x88);
COD2_ASSERT_FIELD(WeaponDef, iHoldFireTime,     0x210);
COD2_ASSERT_FIELD(WeaponDef, iMeleeTime,        0x214);
COD2_ASSERT_FIELD(WeaponDef, iReloadEmptyTime,  0x21c);
COD2_ASSERT_FIELD(WeaponDef, iReloadStartTime,  0x224);
COD2_ASSERT_FIELD(WeaponDef, iDropTime,         0x230);
COD2_ASSERT_FIELD(WeaponDef, iRaiseTime,        0x234);
COD2_ASSERT_FIELD(WeaponDef, iAltDropTime,      0x238);
COD2_ASSERT_FIELD(WeaponDef, iAltRaiseTime,     0x23c);
COD2_ASSERT_FIELD(WeaponDef, quickDropTime,     0x240);
COD2_ASSERT_FIELD(WeaponDef, quickRaiseTime,    0x244);
COD2_ASSERT_FIELD(WeaponDef, bBoltAction,       0x328);
COD2_ASSERT_FIELD(WeaponDef, bADSPositionInfo,  0x32c);
COD2_ASSERT_FIELD(WeaponDef, iAltWeaponIndex,   0x36c);
COD2_ASSERT_FIELD(gitem_t,   pickup_sound,      0x04);
COD2_ASSERT_FIELD(gitem_t,   icon,              0x10);
COD2_ASSERT_FIELD(gitem_t,   giType,            0x1c);
COD2_ASSERT_FIELD(gitem_t,   giTag,             0x20);
COD2_ASSERT_FIELD(itemInfo_t, registered,       0x00);
COD2_ASSERT_FIELD(itemInfo_t, icons,            0x0c);
COD2_ASSERT_FIELD(itemInfo_t, pickupSound,      0x1c);
COD2_ASSERT_FIELD(itemInfo_t, ammoPickupSound,  0x20);
COD2_ASSERT_FIELD(centity_t, localClientNum, 0x220);
COD2_ASSERT_FIELD(centity_t, bMuzzleFlash,   0x1e2);

#if COD2_RECONCILED
/* Mac 0x33c5e0; the tentative legacy declaration above stays zero-filled. */
static const int iSlotPreferenceOrder[2] = {1, 2};
#endif

static void __attribute_regparm__(3) CG_PlayADSAnim(int unusedWeapon, XAnimTree *pAnimTree, int animIndex);
static inline __attribute__((always_inline)) qboolean CG_CanCycleWeapon(cg_t **cgOut, int *serverTimeOut);
int CG_WeaponDObjHandle(int weaponNum);
void CG_Weapons_SetToDefault(int weaponNum, DObjModel_s *dobjModels);
void CG_HoldBreathInit(void);
void CG_SetupWeaponDef(void);
void CG_SelectWeaponIndex(int weaponIndex);
static qboolean __attribute_regparm__(3) CG_CalcMuzzlePoint(int entityNum, vec_t *muzzle, unsigned int flashTag);
void CG_EjectWeaponBrass(entityState_t *ent, int event);
void CG_FireWeapon(centity_t *cent, int event, int barrel);
void CG_RegisterWeapon(int weaponNum);
void CG_RegisterItemVisuals(int itemNum);
void CG_RegisterItems(void);
void CG_UpdateHandViewmodels(const char *handModel);
void CG_SpawnTracer(vec_t *pstart, vec_t *pend);
void CG_WhizbySound(vec_t *vStart, vec_t *vEnd);
void CG_BulletHitClientEvent(int sourceEntityNum, vec_t *position, int surfType, int event);
void CG_AddPlayerWeapon(GfxEntity *parent, playerState_t *ps, centity_t *cent, qboolean bDrawGun);
void CG_AddViewWeapon(playerState_t *ps);
void CG_BulletHitEvent(int sourceEntityNum, vec_t *position, vec_t *normal, vec_t *reflected, int surfType, int event);
void CG_DrawTracer(vec_t *start, vec_t *finish);
#if COD2_RECONCILED
void CG_WeaponSlot_f(void);
#else
void CG_WeaponSlot_f(qboolean next, qboolean ignoreEmpty);
#endif
qboolean CG_SelectFirstWeaponNotInSlot(qboolean bNext, qboolean bIgnoreEmpty);
void CG_CycleWeap(qboolean bNext, qboolean bIgnoreEmpty);
void CG_OutOfAmmoChange(void);
void CG_PrevWeapon_f(void);
void CG_NextWeapon_f(void);
void CG_WeaponRunXModelAnims(playerState_t *ps, weaponInfo_t *weapInfo);
void CG_UpdateViewWeaponAnim(playerState_t *ps);

static void CG_PlayADSAnim_impl(XAnimTree *pAnimTree, int animIndex)
{
    float adsProgress;

    if (animIndex == 0x15) {

        XAnimSetGoalWeight(pAnimTree, 0x15, 1.0f, 0.5f, 0.0f, 0, 1, 0);
        XAnimSetGoalWeight(pAnimTree, 0x16, 0.0f, 0.5f, 0.0f, 0, 0, 0);
    } else {

        XAnimSetGoalWeight(pAnimTree, 0x15, 0.0f, 0.5f, 0.0f, 0, 0, 0);
        XAnimSetGoalWeight(pAnimTree, 0x16, 1.0f, 0.5f, 0.0f, 0, 1, 0);
    }

    adsProgress = cg->predictedPlayerState.fWeaponPosFrac;
    XAnimSetTime(pAnimTree, 0x15, adsProgress);
    XAnimSetTime(pAnimTree, 0x16, 1.0f - adsProgress);
}

static void __attribute_regparm__(3) CG_PlayADSAnim(int unusedWeapon, XAnimTree *pAnimTree, int animIndex)
{
    (void)unusedWeapon;
    CG_PlayADSAnim_impl(pAnimTree, animIndex);
}

int CG_WeaponDObjHandle(int weaponNum)
{
    return weaponNum + 0x400;
}

static inline __attribute__((always_inline)) qboolean CG_HasAssetName(const char *name)
{
    return name && name[0];
}

static inline __attribute__((always_inline)) float CG_WeaponAnimRate(struct XAnim_s *anims, int animIndex, int durationMsec)
{
    float animRate = 0.0f;

    if (durationMsec > 0)
        animRate = (float)XAnimGetLengthMsec(anims, animIndex) / (float)durationMsec;

    return animRate;
}

static snd_alias_list_t *CG_FindSoundAliasWithFallback(const char *name, const char *fallback)
{
    snd_alias_list_t *alias;

    alias = Com_FindSoundAlias(name);
    return alias ? alias : Com_FindSoundAlias(fallback);
}

static float CG_DvarValue(void *dvarImport)
{
    return (*(dvar_t **)dvarImport)->current.value;
}

static void CG_SetHoldBreathChannelVolumes(float frac)
{
    float volumes[11];
    int i;

    if (frac == 0.0f) {
        SND_DeactivateChannelVolumes(1, 0);
        return;
    }

    for (i = 0; i < 11; i++)
        volumes[i] = 1.0f + (cgs->holdBreathParams.sound.channelvolume[i] - 1.0f) * frac;

    SND_SetChannelVolumes(1, volumes, 0);
}

static void CG_UpdateHoldBreathSound(void)
{
    int delayMsec;

    if (cg->holdBreathDelay > 0)
        cg->holdBreathDelay -= cg->frametime;

    if (cg->predictedPlayerState.pm_flags & 0x4000) {
        cg->holdBreathFrac = DiffTrack(1.0f, cg->holdBreathFrac,
                                       CG_DvarValue(imp_player_breath_snd_lerp),
                                       (float)cg->frametime * 0.001f);

        if (cg->holdBreathTime < 0) {
            cg->holdBreathTime = 0;
            if (cg->holdBreathDelay > 0) {
                cg->holdBreathInTime = 0;
            } else {
                cg->holdBreathInTime = CG_PlayClientSoundAlias(cgs->media.playerBreathInSound);
                cg->holdBreathDelay = (int)(CG_DvarValue(imp_player_breath_snd_delay) * 1000.0f);
            }
        } else if (cg->holdBreathTime > cg->holdBreathInTime) {
            CG_PlayClientSoundAlias(cgs->media.playerHeartBeatSound);
        }

        cg->holdBreathTime += cg->frametime;
    } else {
        if (cg->holdBreathTime >= 0) {
            cg->holdBreathTime += cg->frametime;
            if ((int)(CG_DvarValue(imp_player_breath_hold_time) * 1000.0f) < cg->holdBreathTime) {
                CG_PlayClientSoundAlias(cgs->media.playerBreathGaspSound);
            } else if (cg->holdBreathDelay <= 0) {
                CG_PlayClientSoundAlias(cgs->media.playerBreathOutSound);
                cg->holdBreathDelay = (int)(CG_DvarValue(imp_player_breath_snd_delay) * 1000.0f);
            }
        }

        cg->holdBreathTime = -1;
        cg->holdBreathInTime = 0;
        cg->holdBreathFrac = 0.0f;
    }

    CG_SetHoldBreathChannelVolumes(cg->holdBreathFrac);
}

static void CG_Madd(vec3_t out, const vec3_t dir, float scale)
{
    out[0] += dir[0] * scale;
    out[1] += dir[1] * scale;
    out[2] += dir[2] * scale;
}

static void CG_ResetViewWeaponOffsets(cg_t *cg)
{
    cg->gunPitch = cg->refdefViewAngles[0];
    cg->gunYaw = cg->refdefViewAngles[1];
    cg->gunXOfs = 0.0f;
    cg->gunYOfs = 0.0f;
    cg->gunZOfs = 0.0f;
}

void CG_Weapons_SetToDefault(int weaponNum, DObjModel_s *dobjModels)
{
    WeaponDef *weapDef;
    char modelFile[64];

    CG_SetWeaponDefToDefaultWeapon(weaponNum);
    weapDef = (WeaponDef *)BG_GetWeaponDef(weaponNum);
#if COD2_RECONCILED
    Com_Printf("WARNING: gun and/or hand model file for weapon [%s] could not be found, switching to default weapon.\n",
               weapDef->szDisplayName);
#else
    Com_Printf("WARNING: gun and/or hand model file for weapon [%s] could not be found\n",
               weapDef->szDisplayName);
#endif

    if (!weapDef->szGunXModel || !weapDef->szGunXModel[0] ||
        !weapDef->szHandXModel || !weapDef->szHandXModel[0])
        Com_Error(ERR_DROP, "\x15"
                     "CG_RegisterWeapon: No gun and/or hand model specified for default weapon!");

    Com_sprintf(modelFile, sizeof(modelFile), "xmodel/%s", weapDef->szHandXModel);
    dobjModels[0].model = CL_RegisterModel(modelFile);

    Com_sprintf(modelFile, sizeof(modelFile), "xmodel/%s", weapDef->szGunXModel);
    dobjModels[1].model = CL_RegisterModel(modelFile);
}

void CG_HoldBreathInit(void)
{
    cg->holdBreathTime = -1;
    cg->holdBreathInTime = 0;
    cg->holdBreathDelay = 0;
    cg->holdBreathFrac = 0.0f;
}

void CG_SetupWeaponDef(void)
{
    char szString[0x2000];
    char *pszFiles[0x7f];
    char *scan;
    int iNumFiles;
    int i;

    memset(pszFiles, 0, sizeof(pszFiles));
    if (strlen(CL_GetConfigString(7)) >= sizeof(szString))
        Com_Error(ERR_DROP, "\x15" "The server's weapon list is too long");
    strcpy(szString, CL_GetConfigString(7));

    pszFiles[0] = szString;
    iNumFiles = 1;
    scan = szString;

    while (*scan) {
        if (*scan != ' ') {
            scan++;
            continue;
        }

        *scan++ = '\0';
        if (!*scan)
            break;

        if (*scan != ' ') {
            if (iNumFiles == (int)(sizeof(pszFiles) / sizeof(pszFiles[0])))
                Com_Error(ERR_DROP, "\x15" "The server uses more than %i weapons", iNumFiles);
            pszFiles[iNumFiles++] = scan;
        }
    }

    for (i = 0; i < iNumFiles; i++) {
        const char *name = pszFiles[i];

        /* A list changed during a match must begin with the weapons already loaded:
           another name here would be loaded behind them, past the 127 there is room for. */
        if (i < BG_GetNumWeapons() && I_stricmp(BG_GetWeaponDef(i + 1)->szInternalName, name) != 0)
            Com_Error(ERR_DROP, "Weapon index mismatch for '%s'", name);
        if (BG_GetWeaponIndexForName(name, 0) != i + 1)
            Com_Error(ERR_DROP, "Weapon index mismatch for '%s'", name);
    }
}

static inline __attribute__((always_inline)) void CG_SelectWeaponIndex_core(int weaponIndex)
{
    int oldWeaponIndex;
    qboolean keepAds;

    cg->weaponSelectTime = cg->time;

    oldWeaponIndex = cg->weaponSelect;
    if (oldWeaponIndex == weaponIndex)
        return;

    keepAds = weaponIndex && ((WeaponDef *)BG_GetWeaponDef(oldWeaponIndex))->iAltWeaponIndex == weaponIndex;
    cg->weaponSelect = weaponIndex;
    CG_MenuShowNotify(1);

    if (!keepAds)
        CL_SetADS(0);
}

void CG_SelectWeaponIndex(int weaponIndex)
{
    CG_SelectWeaponIndex_core(weaponIndex);
}

static qboolean __attribute_regparm__(3) CG_CalcMuzzlePoint(int entityNum, vec_t *muzzle, unsigned int flashTag)
{
    snapshot_t *snap;
    centity_t *cent;
    void *dobj;
    int entFlags;

    snap = cg->nextSnap;

    if ((snap->ps.pm_flags & 0xc00000) && snap->ps.clientNum == entityNum) {
        muzzle[0] = cg->refdef.vieworg[0];
        muzzle[1] = cg->refdef.vieworg[1];
        muzzle[2] = cg->refdef.vieworg[2];
        return 1;
    }

    cent = &cg_entities[entityNum];
    dobj = Com_GetClientDObj(cent->nextState.number, cent->localClientNum);
    if (!dobj)
        return 0;

    if (CG_DObjGetWorldTagPos(cent, (struct DObj_s *)dobj, flashTag, muzzle))
        return 1;

    muzzle[0] = cent->nextState.pos.trBase[0];
    muzzle[1] = cent->nextState.pos.trBase[1];
    muzzle[2] = cent->nextState.pos.trBase[2];

    if (entityNum > 63)
        return 1;

    Com_DPrintf("No %s in CG_CalcMuzzlePoint on entity %d.\n", SL_ConvertToString(flashTag), entityNum);

    entFlags = cent->nextState.eFlags;
    if (entFlags & 8)
        muzzle[2] += 11.0f;
    else if (entFlags & 4)
        muzzle[2] += 40.0f;
    else
        muzzle[2] += 60.0f;

    return 1;
}

void CG_EjectWeaponBrass(entityState_t *ent, int event)
{
    byte *entBytes;
    weaponInfo_t *weapInfo;
    snapshot_t *snap;
    int weaponNum;
    int bolt[2];
    void *effect;
    unsigned int tagBrass;

    if (!cg_brass->current.enabled)
        return;

    entBytes = (byte *)ent;
    if (*(int *)(entBytes + 4) > 9)
        return;

    weaponNum = *(int *)(entBytes + 0xc8);
    if (!weaponNum)
        return;

    if (weaponNum > BG_GetNumWeapons())
        Com_Error(ERR_DROP, "\x15"
                     "CG_EjectWeaponBrass: ent->weapon > BG_GetNumWeapons()");

    weapInfo = &cg_weaponsArray[weaponNum];
    effect = weapInfo->lastShotEjectEffect;
    if (event != 0xa0 || !effect) {
        effect = weapInfo->shellEjectEffect;
        if (!effect)
            return;
    }

    snap = cg->nextSnap;
    if ((snap->ps.pm_flags & 0xc00000) && ent->number == snap->ps.clientNum)
        bolt[0] = weaponNum + 0x400;
    else
        bolt[0] = ent->number;

    tagBrass = scr_const.tag_brass;
    bolt[1] = FX_GetBoneIndex(bolt[0], tagBrass);
    if (bolt[1] < 0)
        return;

    FX_PlayEntityEffect( (EffectTemplate *)(effect), ejectBrassCasingOrigin, 0, (const FxBoltInfo *)(bolt));
}

static qboolean CG_IsLocalClientEntity(cg_t *cg, entityState_t *ent)
{
    snapshot_t *snap = cg->nextSnap;

    return (snap->ps.pm_flags & 0xc00000) && ent->number == snap->ps.clientNum;
}

static inline __attribute__((always_inline)) qboolean CG_IsLocalClientEntity_inl(cg_t *cg, entityState_t *ent)
{
    snapshot_t *snap = cg->nextSnap;

    return (snap->ps.pm_flags & 0xc00000) && ent->number == snap->ps.clientNum;
}

static inline __attribute__((always_inline)) void CG_GetFireWeaponSoundOrigin(centity_t *cent, entityState_t *ent, weaponInfo_t *weapInfo, vec_t *origin)
{
    unsigned int tagFlash;

    tagFlash = scr_const.tag_flash;

    if (CG_IsLocalClientEntity_inl(cg, ent)) {
        struct DObj_s *viewModel = weapInfo->viewModelDObj;

        if (viewModel && CG_DObjGetViewModelTagPos(viewModel, tagFlash, origin))
            return;
    } else {
        struct DObj_s *obj = (DObj_s *)(Com_GetClientDObj(ent->number, cent->localClientNum));

        if (obj && CG_DObjGetWorldTagPos(cent, obj, tagFlash, origin))
            return;
    }

    BG_EvaluateTrajectory(&ent->pos, cg->time, origin);
}

static inline __attribute__((always_inline)) void CG_PlayFireWeaponEffect(centity_t *cent, entityState_t *ent, int barrel)
{
    snapshot_t *snap;
    weaponInfo_t *weapInfo;
    void *fx;
    unsigned int flashTag;
    int bolt[2];
    qboolean localTurret;

    if (ent->eType != 9)
        return;

    snap = cg->nextSnap;
    localTurret = 0;
    if (!cg->renderingThirdPerson && (snap->ps.eFlags & 0x300) && snap->ps.viewlocked_entNum == ent->number)
        localTurret = 1;

    weapInfo = &cg_weaponsArray[ent->weapon];
    fx = (void *)(localTurret ? weapInfo->viewFlashEffect : weapInfo->worldFlashEffect);
    if (!fx)
        return;

    flashTag = *(unsigned short *)s_barrelTags[barrel];
    bolt[0] = ent->number;
    bolt[1] = FX_GetBoneIndex(ent->number, flashTag);
    if (bolt[1] < 0)
        return;

    FX_PlayEntityEffect( (EffectTemplate *)(fx), (vec_t *)&((centity_t *)cent)->lerpOrigin[0], 0, (const FxBoltInfo *)(bolt));
}

void CG_FireWeapon(centity_t *cent, int event, int barrel)
{
    entityState_t *ent;
    weaponInfo_t *weapInfo;
    WeaponDef *weapDef;
    snd_alias_list_t *fireSound;
    vec3_t origin;
    int duration;

    ent = &cent->nextState;
    if (!ent->weapon)
        return;

    if (ent->weapon > BG_GetNumWeapons())
        Com_Error(ERR_DROP, "\x15"
                     "CG_FireWeapon: ent->weapon > BG_GetNumWeapons()");

    weapInfo = &cg_weaponsArray[ent->weapon];
    BG_GetWeaponDef(ent->weapon);
    cent->bMuzzleFlash = 1;

    if (CG_IsLocalClientEntity_inl(cg, ent))
        BG_WeaponFireRecoil(&cg->predictedPlayerState, cg->vGunSpeed, cg->kickAVel);

    CG_PlayFireWeaponEffect(cent, ent, barrel);

    fireSound = weapInfo->flashSound;
    if (weapInfo->flashSoundPlayer && CG_IsLocalClientEntity_inl(cg, ent))
        fireSound = weapInfo->flashSoundPlayer;

    if (event == 0xa0) {
        if (weapInfo->lastShotSoundPlayer && CG_IsLocalClientEntity_inl(cg, ent))
            fireSound = weapInfo->lastShotSoundPlayer;
        else if (weapInfo->lastShotSound)
            fireSound = weapInfo->lastShotSound;
    }

    if (fireSound) {
        CG_GetFireWeaponSoundOrigin(cent, ent, weapInfo, origin);
        duration = CG_PlaySoundAlias(ent->number, origin, fireSound);
        if (ent->eType == 1)
            CG_CompassAddWeaponPingInfo(cent, origin, duration);
    }

    weapDef = (WeaponDef *)BG_GetWeaponDef(ent->weapon);
    if (!weapDef->bBoltAction)
        CG_EjectWeaponBrass(ent, event);
}

void CG_RegisterWeapon(int weaponNum)
{
    WeaponDef *weapDef;
    weaponInfo_t *weapInfo;
    itemInfo_t *itemInfo;
    struct XAnim_s *pAnims;
    struct XAnimTree_s *pAnimTree;
    DObjModel_s dobjModels[2];
    char modelFile[64];
    int dobjHandle;
    int i;

    removeMeWhenMPStopsCrashingInHere = weaponNum;

    if (!weaponNum)
        return;

    weapInfo = &cg_weaponsArray[weaponNum];
    weapDef = (WeaponDef *)BG_GetWeaponDef(weaponNum);
    if (weapInfo->registered)
        return;

    SCR_UpdateScreen();
    memset(weapInfo, 0, sizeof(*weapInfo));
    weapInfo->registered = 1;
    weapInfo->item = &((gitem_t *)imp_bg_itemlist)[weaponNum];
    itemInfo = &cg_itemsArray[weaponNum];

    CG_RegisterItemVisuals(weaponNum);
    weapInfo->iPrevAnim = -1;

    if (weapDef->szGunXModel[0]) {
        if (!CG_HasAssetName(weapDef->szHandXModel))
            Com_Error(ERR_DROP, "\x15"
                         "CG_RegisterWeapon: No hand model specified for [%s]",
                      weapDef->szDisplayName);

        dobjModels[0].boneName = 0;
        dobjModels[0].ignoreCollision = 0;
        dobjModels[1].boneName = "tag_weapon";
        dobjModels[1].ignoreCollision = 0;

        Com_sprintf(modelFile, sizeof(modelFile), "xmodel/%s", weapDef->szHandXModel);
        dobjModels[0].model = CL_RegisterModel(modelFile);

        Com_sprintf(modelFile, sizeof(modelFile), "xmodel/%s", weapDef->szGunXModel);
        dobjModels[1].model = CL_RegisterModel(modelFile);

        if (XModelBad(dobjModels[0].model) || XModelBad(dobjModels[1].model))
            CG_Weapons_SetToDefault(weaponNum, dobjModels);

        if (!CG_HasAssetName(weapDef->szXAnims[1]))
            Com_Error(ERR_DROP, "\x15"
                         "CG_RegisterWeapon: No idle anim specified for [%s]",
                      weapDef->szDisplayName);

        pAnims = XAnimCreateAnims("VIEWMODEL", 0x17, Hunk_AllocXAnimClient);
        XAnimBlend(pAnims, 0, "root", 1, 0x16, 0);

        for (i = 1; i < 0x17; i++) {
            if (weapDef->szXAnims[i][0]) {
                XAnimPrecache(weapDef->szXAnims[i], Hunk_AllocXAnimPrecache);
                XAnimCreate(pAnims, i, weapDef->szXAnims[i]);
            } else {
                XAnimPrecache(weapDef->szXAnims[1], Hunk_AllocXAnimPrecache);
                XAnimCreate(pAnims, i, weapDef->szXAnims[1]);
            }
        }

        pAnimTree = (struct XAnimTree_s *)XAnimCreateTree(pAnims, Hunk_AllocXAnimClient);
        weapInfo->tree = pAnimTree;

        for (i = 0; i < 0x17; i++)
            weapInfo->viewModelAnimRates[i] = 1.0f;

        weapInfo->viewModelAnimRates[4] = CG_WeaponAnimRate(pAnims, 4, weapDef->iHoldFireTime);
        weapInfo->viewModelAnimRates[7] = CG_WeaponAnimRate(pAnims, 7, weapDef->iMeleeTime);
        weapInfo->viewModelAnimRates[8] = CG_WeaponAnimRate(pAnims, 8, weapDef->iReloadTime);
        weapInfo->viewModelAnimRates[9] = CG_WeaponAnimRate(pAnims, 9, weapDef->iReloadEmptyTime);
        weapInfo->viewModelAnimRates[10] = CG_WeaponAnimRate(pAnims, 10, weapDef->iReloadStartTime);
        weapInfo->viewModelAnimRates[11] = CG_WeaponAnimRate(pAnims, 11, weapDef->iReloadTime);
        weapInfo->viewModelAnimRates[12] = CG_WeaponAnimRate(pAnims, 12, weapDef->iRaiseTime);
        weapInfo->viewModelAnimRates[13] = CG_WeaponAnimRate(pAnims, 13, weapDef->iDropTime);
        weapInfo->viewModelAnimRates[14] = CG_WeaponAnimRate(pAnims, 14, weapDef->iAltRaiseTime);
        weapInfo->viewModelAnimRates[15] = CG_WeaponAnimRate(pAnims, 15, weapDef->iAltDropTime);
        weapInfo->viewModelAnimRates[16] = CG_WeaponAnimRate(pAnims, 16, weapDef->quickRaiseTime);
        weapInfo->viewModelAnimRates[17] = CG_WeaponAnimRate(pAnims, 17, weapDef->quickDropTime);

        if (weapDef->szXAnims[21][0] && XAnimIsLooped(pAnims, 0x15))
            Com_Error(ERR_DROP, "\x15"
                         "CG_RegisterWeapon: ADS anim [%s] cannot be looping",
                      weapDef->szXAnims[21]);

        if (weapDef->szXAnims[22][0] && XAnimIsLooped(pAnims, 0x16))
            Com_Error(ERR_DROP, "\x15"
                         "CG_RegisterWeapon: ADS anim [%s] cannot be looping",
                      weapDef->szXAnims[22]);

        dobjHandle = weaponNum + 0x400;
        Com_ClientDObjCreate(dobjModels, 2, pAnimTree, dobjHandle);
        weapInfo->viewModelDObj = (DObj_s *)(Com_GetClientDObj(dobjHandle, 0));
        I_strncpyz(weapInfo->handModel, weapDef->szHandXModel, sizeof(weapInfo->handModel));

        XAnimClearTreeGoalWeights(pAnimTree, 0, 0);
        XAnimSetGoalWeight(pAnimTree, 0, 1.0f, 0.0f, weapInfo->viewModelAnimRates[0], 0, 1, 0);
        XAnimSetGoalWeight(pAnimTree, 1, 1.0f, 0.0f, weapInfo->viewModelAnimRates[1], 0, 1, 0);

        if (weapDef->szXAnims[22][0]) {
            XAnimSetGoalWeight(pAnimTree, 0x16, 1.0f, 0.0f, 0.0f, 0, 1, 0);
            XAnimSetTime(pAnimTree, 0x16, 1.0f);
        }

        DObjUpdateClientInfo(weapInfo->viewModelDObj, 0.05f);
    }

    if (weapDef->szWorldModel[0]) {
        weapInfo->worldSurfModel = CL_RegisterModel(weapDef->szWorldModel);
        if (!weapInfo->worldSurfModel)
            Com_Printf("WARNING: Weapon %s could not load world model\n", weapDef->szWorldModel);
    }

    if (weapDef->szReticleCenter[0])
        weapInfo->hReticleCenter = (MaterialHandle)CL_RegisterMaterialNoMip(weapDef->szReticleCenter, 7);

    if (weapDef->szReticleSide[0])
        weapInfo->hReticleSide = (MaterialHandle)CL_RegisterMaterialNoMip(weapDef->szReticleSide, 7);

    if (weapDef->szOverlayMaterial[0])
        weapInfo->hADSOverlay = (MaterialHandle)CL_RegisterMaterialNoMip(weapDef->szOverlayMaterial, 7);

    if (weapDef->szViewFlashEffect[0])
        weapInfo->viewFlashEffect = (struct EffectTemplate *)FX_RegisterEffect(weapDef->szViewFlashEffect);

    if (weapDef->szWorldFlashEffect[0])
        weapInfo->worldFlashEffect = (struct EffectTemplate *)FX_RegisterEffect(weapDef->szWorldFlashEffect);

    weapInfo->missileSound = Com_FindSoundAlias(weapDef->szProjectileSound);
    weapInfo->pullbackSound = Com_FindSoundAlias(weapDef->szPullbackSound);
    weapInfo->flashSound = Com_FindSoundAlias(weapDef->szFireSound);
    weapInfo->flashSoundPlayer = Com_FindSoundAlias(weapDef->szFireSoundPlayer);
    weapInfo->lastShotSound = Com_FindSoundAlias(weapDef->szFireLastSound);
    weapInfo->lastShotSoundPlayer = Com_FindSoundAlias(weapDef->szFireLastSoundPlayer);
    weapInfo->meleeSwipeSound = Com_FindSoundAlias(weapDef->meleeSwipeSound);
    weapInfo->rechamberSound = Com_FindSoundAlias(weapDef->szRechamberSound);
    weapInfo->rechamberSoundPlayer = Com_FindSoundAlias(weapDef->szRechamberSoundPlayer);
    weapInfo->reloadSound = Com_FindSoundAlias(weapDef->szReloadSound);
    weapInfo->reloadSoundPlayer = Com_FindSoundAlias(weapDef->szReloadSoundPlayer);
    weapInfo->reloadEmptySound = Com_FindSoundAlias(weapDef->szReloadEmptySound);
    weapInfo->reloadEmptySoundPlayer = Com_FindSoundAlias(weapDef->szReloadEmptySoundPlayer);
    weapInfo->reloadStartSound = Com_FindSoundAlias(weapDef->szReloadStartSound);
    weapInfo->reloadStartSoundPlayer = Com_FindSoundAlias(weapDef->szReloadStartSoundPlayer);
    weapInfo->reloadEndSound = Com_FindSoundAlias(weapDef->szReloadEndSound);
    weapInfo->reloadEndSoundPlayer = Com_FindSoundAlias(weapDef->szReloadEndSoundPlayer);
    weapInfo->raiseSound = CG_FindSoundAliasWithFallback(weapDef->szRaiseSound, "weap_raise");
    weapInfo->altSwitchSound = Com_FindSoundAlias(weapDef->szAltSwitchSound);
    weapInfo->putawaySound = CG_FindSoundAliasWithFallback(weapDef->szPutawaySound, "weap_putaway");
    weapInfo->noteTrackSound[0] = Com_FindSoundAlias(weapDef->szNoteTrackSoundA);
    weapInfo->noteTrackSound[1] = Com_FindSoundAlias(weapDef->szNoteTrackSoundB);
    weapInfo->noteTrackSound[2] = Com_FindSoundAlias(weapDef->szNoteTrackSoundC);
    weapInfo->noteTrackSound[3] = Com_FindSoundAlias(weapDef->szNoteTrackSoundD);

    if (!itemInfo->pickupSound)
        itemInfo->pickupSound = Com_FindSoundAlias("weap_pickup");

    itemInfo->ammoPickupSound = CG_FindSoundAliasWithFallback(weapDef->szAmmoPickupSound, "weap_ammo_pickup");

    if (weapDef->szShellEjectEffect[0])
        weapInfo->shellEjectEffect = (struct EffectTemplate *)FX_RegisterEffect(weapDef->szShellEjectEffect);

    if (weapDef->szLastShotEjectEffect[0])
        weapInfo->lastShotEjectEffect = (struct EffectTemplate *)FX_RegisterEffect(weapDef->szLastShotEjectEffect);
    else
        weapInfo->lastShotEjectEffect = weapInfo->shellEjectEffect;

    if (weapDef->szProjectileModel[0]) {
        weapInfo->missileSurfModel = CL_RegisterModel(weapDef->szProjectileModel);
        if (!weapInfo->missileSurfModel)
            Com_Error(ERR_DROP, "\x15Weapon %s does not specify a valid projectile model (%s)\n", weapDef->szInternalName, weapDef->szWorldModel);
    }

    if (weapDef->szProjExplosionEffect[0])
        weapInfo->projExplosionEffect = (struct EffectTemplate *)FX_RegisterEffect(weapDef->szProjExplosionEffect);

    weapInfo->projExplosionSound = Com_FindSoundAlias(weapDef->szProjExplosionSound);

    if (weapDef->szProjTrailEffect[0])
        weapInfo->projTrailEffect = (struct EffectTemplate *)FX_RegisterEffect(weapDef->szProjTrailEffect);

    weapInfo->missileDlight = (float)weapDef->iProjectileDLight;

    if (weapDef->szHudIcon[0]) {
        weapInfo->hHudIcon = (MaterialHandle)CL_RegisterMaterial(weapDef->szHudIcon, 7);
#if COD2_SYSTEM_SDK
        cgs->media.hintMaterials[weaponNum + 4] = weapInfo->hHudIcon;
#else
        cgs->media.hintMaterials[weaponNum + 2] = weapInfo->hHudIcon;
#endif
    } else {
#if COD2_SYSTEM_SDK
        cgs->media.hintMaterials[weaponNum + 4] = cgs->media.hintMaterials[2];
#else
        cgs->media.hintMaterials[weaponNum + 2] = cgs->media.hintMaterials[0];
#endif
    }

    if (weapDef->killIcon[0]) {
        CL_RegisterMaterial(weapDef->killIcon, 7);
        CL_RegisterHudMsgIconMaterial(weapDef->killIcon);
    }

    if (weapDef->szModeIcon[0])
        weapInfo->hModeIcon = (MaterialHandle)CL_RegisterMaterial(weapDef->szModeIcon, 7);

    weapInfo->pszTranslatedDisplayName = SEH_StringEd_GetString(weapDef->szDisplayName);
    if (!weapInfo->pszTranslatedDisplayName) {
        if (loc_warnings->current.enabled) {
            if (loc_warningsAsErrors->current.enabled)
                Com_Error(ERR_LOCALIZATION, "Weapon %s: Could not translate display name \"%s\"", weapDef->szInternalName, weapDef->szDisplayName);
            else
                Com_Printf("^3WARNING: Weapon %s: Could not translate display name \"%s\"\n", weapDef->szInternalName, weapDef->szDisplayName);
        }
        weapInfo->pszTranslatedDisplayName = weapDef->szDisplayName;
    }

    weapInfo->pszTranslatedModename = SEH_StringEd_GetString(weapDef->szModeName);
    if (!weapInfo->pszTranslatedModename) {
        if (loc_warnings->current.enabled) {
            if (loc_warningsAsErrors->current.enabled)
                Com_Error(ERR_LOCALIZATION, "Weapon %s: Could not translate mode name \"%s\"", weapDef->szInternalName, weapDef->szModeName);
            else
                Com_Printf("^3WARNING: Weapon %s: Could not translate mode name \"%s\"\n", weapDef->szInternalName, weapDef->szModeName);
        }
        weapInfo->pszTranslatedModename = weapDef->szModeName;
    }

    weapInfo->pszTranslatedAIOverlayDescription = SEH_StringEd_GetString(weapDef->szOverlayName);
    if (!weapInfo->pszTranslatedAIOverlayDescription) {
        if (loc_warnings->current.enabled) {
            if (loc_warningsAsErrors->current.enabled)
                Com_Error(ERR_LOCALIZATION, "Weapon %s: Could not translate AI overlay description \"%s\"", weapDef->szInternalName, weapDef->szOverlayName);
            else
                Com_Printf("^3WARNING: Weapon %s: Could not translate AI overlay description \"%s\"\n", weapDef->szInternalName, weapDef->szOverlayName);
        }
        weapInfo->pszTranslatedAIOverlayDescription = weapDef->szOverlayName;
    }
}

void CG_RegisterItemVisuals(int itemNum)
{
    itemInfo_t *itemInfo;
    gitem_t *item;
    int i;

    itemInfo = &cg_itemsArray[itemNum];
    if (itemInfo->registered)
        return;

    item = &bg_itemlist[itemNum];
    itemInfo->registered = 0;

    for (i = 0; i < 2; i++) {
        if (item->world_model[i] && item->world_model[i][0]) {
            SCR_UpdateScreen();
            itemInfo->models[i] = CL_RegisterModel(item->world_model[i]);
        }
    }

    itemInfo->icons[0] = CL_RegisterMaterial(item->icon, 7);

    if (item->pickup_sound)
        itemInfo->pickupSound = Com_FindSoundAlias(item->pickup_sound);

    itemInfo->ammoPickupSound = itemInfo->pickupSound;

    if (item->giType == IT_WEAPON)
        CG_RegisterWeapon(item->giTag);

    itemInfo->registered = 1;
}

void CG_RegisterItems(void)
{
    char items[0x109];
    int itemCount;
    int i;

#if COD2_RECONCILED && defined(COD2_CODX) && COD2_CODX
    if (strlen(CL_GetConfigString(8)) >= sizeof(items) - 1) {
        Com_Error(ERR_DROP, "CG_RegisterItems: overflowed");
    }
    strcpy(items, CL_GetConfigString(8));
    itemCount = *(int *)imp_bg_numItems;
#else
    I_strncpyz(items, CL_GetConfigString(8), sizeof(items));
    itemCount = *(int *)imp_bg_numItems;
    int suppliedItems = (int)strlen(items) * 4;
    if (itemCount > suppliedItems)
        itemCount = suppliedItems;
#endif

    for (i = 1; i < itemCount; i++) {
        int c = (signed char)items[i >> 2];

        if (c <= '9') {
            if (((c - '0') >> (i & 3)) & 1)
                CG_RegisterItemVisuals(i);
        } else {
            if (((c - 'W') >> (i & 3)) & 1)
                CG_RegisterItemVisuals(i);
        }
    }
}

void CG_UpdateHandViewmodels(const char *handModel)
{
    int weaponIdx;

    for (weaponIdx = 1; weaponIdx <= BG_GetNumWeapons(); weaponIdx++) {
        weaponInfo_t *weapInfo;
        WeaponDef *weapDef;
        struct XAnimTree_s *pAnimTree;
        DObjModel_s dobjModels[2];
        int dobjHandle;
        char modelFile[64];

        weapInfo = &cg_weaponsArray[weaponIdx];
        if (!strcmp(weapInfo->handModel, handModel))
            continue;

        if (!weaponIdx)
            continue;

        weapDef = (WeaponDef *)BG_GetWeaponDef(weaponIdx);
        if (!weapInfo->viewModelDObj)
            continue;

        if (!weapDef->szGunXModel[0])
            continue;

        pAnimTree = DObjGetTree(weapInfo->viewModelDObj);
        dobjHandle = weaponIdx + 0x400;
        Com_SafeClientDObjFree(dobjHandle);

        dobjModels[0].boneName = 0;
        dobjModels[0].ignoreCollision = 0;
        dobjModels[1].boneName = "tag_weapon";
        dobjModels[1].ignoreCollision = 0;
        dobjModels[0].model = CL_RegisterModel(handModel);

        Com_sprintf(modelFile, sizeof(modelFile), "xmodel/%s", weapDef->szGunXModel);
        dobjModels[1].model = CL_RegisterModel(modelFile);

        if (XModelBad(dobjModels[0].model) || XModelBad(dobjModels[1].model))
            CG_Weapons_SetToDefault(weaponIdx, dobjModels);

        Com_ClientDObjCreate(dobjModels, 2, pAnimTree, dobjHandle);
        weapInfo->viewModelDObj = (DObj_s *)(Com_GetClientDObj(dobjHandle, 0));
        I_strncpyz(weapInfo->handModel, handModel, 0x40);
        DObjUpdateClientInfo(weapInfo->viewModelDObj, 0.05f);
    }
}

void CG_SpawnTracer(vec_t *pstart, vec_t *pend)
{
    vec3_t start;
    vec3_t dir;
    float dist;
    float speed;
    int time;
    int tracerDelay;
    localEntity_t *le;

    start[0] = pstart[0];
    start[1] = pstart[1];
    start[2] = pstart[2];

    dir[0] = pend[0] - start[0];
    dir[1] = pend[1] - start[1];
    dir[2] = pend[2] - start[2];

    dist = Vec3Normalize(dir);
    le = CG_AllocLocalEntity();
    le->leType = LE_MOVING_TRACER;
    le->tracerClipDist = dist;

    time = cg->time;
    tracerDelay = cg->frametime;
    if (tracerDelay)
#if COD2_RECONCILED
        time -= (Com_CrtRand() % tracerDelay) / 2;
#else
        time -= (rand() % tracerDelay) / 2;
#endif

    speed = cg_tracerSpeed->current.value;
#if COD2_APPLE_SDK
    le->endTime = time - (int)((dist / speed) * -1000.0f);
#else
    le->endTime = time + (int)((dist * 1000.0f) / speed);
#endif
    le->pos.trType = TR_LINEAR;
    le->pos.trTime = time;

    le->pos.trBase[0] = start[0];
    le->pos.trBase[1] = start[1];
    le->pos.trBase[2] = start[2];

    le->pos.trDelta[0] = speed * dir[0];
    le->pos.trDelta[1] = speed * dir[1];
    le->pos.trDelta[2] = speed * dir[2];
}

void CG_WhizbySound(vec_t *vStart, vec_t *vEnd)
{
    vec3_t vDelta;
    vec3_t vDir;
    vec3_t vProjPos;
    vec3_t vieworg;
    float segmentLen;
    float projLen;
    float distanceToView;

    vDelta[0] = vEnd[0] - vStart[0];
    vDelta[1] = vEnd[1] - vStart[1];
    vDelta[2] = vEnd[2] - vStart[2];
    Vec3NormalizeTo(vDelta, vDir);

    segmentLen = vDir[0] * vDelta[0] + vDir[1] * vDelta[1] + vDir[2] * vDelta[2];

    vieworg[0] = cg->refdef.vieworg[0];
    vieworg[1] = cg->refdef.vieworg[1];
    vieworg[2] = cg->refdef.vieworg[2];

    projLen = (vieworg[0] - vStart[0]) * vDir[0] + (vieworg[1] - vStart[1]) * vDir[1] + (vieworg[2] - vStart[2]) * vDir[2];

    if (projLen < 64.0f || projLen + 64.0f > segmentLen)
        return;

    vProjPos[0] = vStart[0] + projLen * vDir[0];
    vProjPos[1] = vStart[1] + projLen * vDir[1];
    vProjPos[2] = vStart[2] + projLen * vDir[2];

    vDelta[0] = vProjPos[0] - vieworg[0];
    vDelta[1] = vProjPos[1] - vieworg[1];
    vDelta[2] = vProjPos[2] - vieworg[2];
    distanceToView = sqrtf(vDelta[0] * vDelta[0] + vDelta[1] * vDelta[1] + vDelta[2] * vDelta[2]);
    if (distanceToView > 140.0f)
        return;

    vProjPos[0] += -16.0f * vDir[0];
    vProjPos[1] += -16.0f * vDir[1];
    vProjPos[2] += -16.0f * vDir[2];

    CG_PlaySoundAlias(0x3fe, vProjPos, cgs->media.bulletWhizby);
}

#if COD2_RECONCILED && defined(COD2_CODX) && COD2_CODX
static void CG_Cod2xDebugBullet(int sourceEntityNum, const vec_t *position)
{
    static const vec4_t red = {1, 0, 0, 1}, yellow = {1, 1, 0, 1};
    vec3_t muzzle, start, end;
    int axis, i;
    if (!Cod2x_DebugBullets())
        return;
    /* CoD2x labels the shooter "clientNum" and the barrel tag "sourceEntityNum". */
    Com_Printf("CG_BulletHitEvent called: clientNum=%d, sourceEntityNum=%d, end=(%.2f, %.2f, %.2f)\n",
               sourceEntityNum, *(unsigned short *)s_barrelTags[0], position[0], position[1], position[2]);
    for (axis = 0; axis < 3; ++axis) {
        for (i = 0; i < 3; ++i)
            start[i] = end[i] = position[i];
        start[axis] -= 3;
        end[axis] += 3;
        CL_AddDebugLine(start, end, red, 0, 1000, 0);
    }
    if (CG_CalcMuzzlePoint(sourceEntityNum, muzzle, *(unsigned short *)s_barrelTags[0]))
        CL_AddDebugLine(muzzle, position, yellow, 0, 1000, 0);
}
#endif

void CG_BulletHitClientEvent(int sourceEntityNum, vec_t *position, int surfType, int event)
{
#if COD2_RECONCILED && defined(COD2_CODX) && COD2_CODX
    CG_Cod2xDebugBullet(sourceEntityNum, position);
#endif
    snapshot_t *snap;
    snd_alias_list_t *alias;
    unsigned int flashTag;
    vec3_t muzzle;
    float tracerChance;

    if (event == 0xb9)
        alias = cgs->media.bulletHitSmallSound[surfType];
    else if (event == 0xb7)
        alias = cgs->media.bulletHitLargeSound[surfType];
    else
        alias = cgs->media.shotgunHitSound[surfType];

    CG_PlaySoundAlias(0x3fe, position, alias);

    flashTag = *(unsigned short *)s_barrelTags[0];
    tracerChance = cg_tracerChance->current.value;
    if (tracerChance <= 0.0f)
        return;

    if (!CG_CalcMuzzlePoint(sourceEntityNum, muzzle, flashTag))
        return;

    snap = cg->nextSnap;
    if (!((snap->ps.pm_flags & 0xc00000) && snap->ps.clientNum == sourceEntityNum)) {
#if COD2_RECONCILED
        int randInt = Com_CrtRand();
#else
        int randInt = rand();
#endif
        float randValue;

        if (randInt < 0) {
            unsigned int adjusted = ((unsigned int)randInt >> 1) | (randInt & 1);
            randValue = (float)adjusted * 2.0f;
        } else {
            randValue = (float)randInt;
        }

#if COD2_RECONCILED
        if ((COM_CRT_RAND_MAX + 1.0f) * tracerChance > randValue)
#else
        if (2147483648.0f * tracerChance > randValue)
#endif
            CG_SpawnTracer(muzzle, position);
    }

    CG_WhizbySound(muzzle, position);
}

void CG_AddPlayerWeapon(GfxEntity *parent, playerState_t *ps, centity_t *cent, qboolean bDrawGun)
{
    entityState_t *ent;
    playerState_t *playerState;
    weaponInfo_t *weapInfo;
    int weaponNum;
    qboolean bViewModel;
    qboolean isLocalClientEntity;

    ent = &cent->nextState;
    isLocalClientEntity = CG_IsLocalClientEntity(cg, ent);

    if (ps) {
        playerState = ps;
        weaponNum = BG_GetViewmodelWeaponIndex(playerState);
        bViewModel = 1;
    } else {
        playerState = 0;
        weaponNum = ent->weapon;
        bViewModel = 0;
    }

    if (weaponNum <= 0)
        return;

    if (ent->eFlags & 0x300)
        return;

    weapInfo = &cg_weaponsArray[weaponNum];

    if (bViewModel) {
        if (bDrawGun) {
            GfxEntity gun;
            GfxModel model;
            GfxEntity *skinEnt;

            memset(&gun, 0, sizeof(gun));
            gun.renderFxFlags = 0x8c;
            gun.materialRGBA[0] = 0xff;
            gun.materialRGBA[1] = 0xff;
            gun.materialRGBA[2] = 0xff;
            gun.materialRGBA[3] = 0xff;

            gun.lighting.origin[0] = playerState->origin[0];
            gun.lighting.origin[1] = playerState->origin[1];
            gun.lighting.origin[2] = playerState->origin[2] + playerState->viewHeightCurrent;
            AddLeanToPosition(gun.lighting.origin, playerState->viewangles[1],
                              playerState->leanf, 16.0f, 20.0f);

            gun.origin[0] = parent->origin[0];
            gun.origin[1] = parent->origin[1];
            gun.origin[2] = parent->origin[2];
            AxisCopy(parent->axis, gun.axis);

            model.obj = weapInfo->viewModelDObj;
            skinEnt = R_AddRefEntityToScene(&gun, model, 0);
            {
                static int apwTrace;
                if (apwTrace < 8) {
                    if (COD2_DEBUG_ENV("DBGSPAM"))
                        fprintf(stderr, "[viewmodel] AddPlayerWeapon: dObj=%p skinEnt=%p gunOrg=(%.0f,%.0f,%.0f) lightOrg=(%.0f,%.0f,%.0f) registered=%d\n",
                                (void *)weapInfo->viewModelDObj, (void *)skinEnt,
                                gun.origin[0], gun.origin[1], gun.origin[2],
                                gun.lighting.origin[0], gun.lighting.origin[1], gun.lighting.origin[2],
                                weapInfo->registered);
                    ++apwTrace;
                }
            }
            if (skinEnt)
                R_SkinGfxEntityDelayed(skinEnt);
        }

        cg->viewModelOrigin[0] = parent->origin[0];
        cg->viewModelOrigin[1] = parent->origin[1];
        cg->viewModelOrigin[2] = parent->origin[2];
        AxisCopy(parent->axis, cg->viewModelAxis);
        AxisToAngles(cg->viewModelAxis, cg->viewModelAngles);

        if (weapInfo->viewModelDObj) {
            int boneIndex;

            boneIndex = DObjGetBoneIndex(weapInfo->viewModelDObj, scr_const.tag_brass);
            if (boneIndex > -1) {
                DObjAnimMat *rotTransArray = DObjGetRotTransArray(weapInfo->viewModelDObj);
                if (rotTransArray) {
                    vec3_t entAxis[4];

                    AxisCopy(parent->axis, entAxis);
                    entAxis[3][0] = parent->origin[0];
                    entAxis[3][1] = parent->origin[1];
                    entAxis[3][2] = parent->origin[2];
                    MatrixTransformVector43(rotTransArray[boneIndex].trans, entAxis, ejectBrassCasingOrigin);
                }
            }
        }

        CG_UpdateHoldBreathSound();
    }

    if (!cent->bMuzzleFlash)
        return;

    if (isLocalClientEntity && !bViewModel)
        return;

    cent->bMuzzleFlash = 0;

    if (!bDrawGun)
        return;

    {
        int bolt[2];
        void *fx;
        const vec_t *origin;

        if (bViewModel) {
            fx = weapInfo->viewFlashEffect;
            origin = cg->viewModelOrigin;
            bolt[0] = CG_WeaponDObjHandle(weaponNum);
        } else {
            fx = weapInfo->worldFlashEffect;
            origin = cent->lerpOrigin;
            bolt[0] = ent->number;
        }

        if (!fx)
            return;

        bolt[1] = FX_GetBoneIndex(bolt[0], *(unsigned short *)s_barrelTags[0]);
        if (bolt[1] < 0)
            return;

        FX_PlayEntityEffect( (EffectTemplate *)(fx), origin, 0, (const FxBoltInfo *)(bolt));
    }
}

#if COD2_RECONCILED
extern void AngleVectors(const vec_t *angles, vec_t *forward, vec_t *right, vec_t *up);
extern float GetLeanFraction(float fraction);
extern float AngleNormalize360(float angle);

/* Mac 0x1da2f8: position is built in the previous viewmodel frame, then the
 * weapon-angle calculation updates that frame and its persistent recoil state. */
void CG_AddViewWeapon(playerState_t *ps)
{
    playerState_t *predicted;
    playerEntity_t *pe;
    WeaponDef *weapDef;
    GfxEntity hand;
    weaponState_t ws;
    vec3_t target, offset, forward, right, up, weaponAngles;
    vec3_t baseAxis[3], weaponAxis[3];
    const float *move;
    const float *stance;
    float swayScale, fraction, minSpeed, moveRate, step, delta;
    float zoom;
    int remaining, elapsed, weaponIndex, i;
    qboolean drawGun;

    if (ps->pm_type == 4 || ps->pm_type == 5 || cg->renderingThirdPerson)
        return;

    drawGun = !cg->cubemapShot && cg_drawGun->current.enabled && !CG_GetWeapReticleZoom(&zoom);
    if (cg->testGun || (ps->eFlags & 0x300))
        return;

    weaponIndex = BG_GetViewmodelWeaponIndex(ps);
#    ifdef VM_TRACE
    {
        static int n;
        if (n++ < 40 || (n % 120) == 0)
            fprintf(stderr, "[vm] AddViewWeapon: pm_type=%d 3rd=%d eFlags=0x%x drawGun=%d weaponIdx=%d cubemap=%d\n",
                    ps->pm_type, cg->renderingThirdPerson, ps->eFlags, drawGun, weaponIndex, cg->cubemapShot);
        fflush(stderr);
    }
#    endif
    if (weaponIndex <= 0) {
        CG_ResetViewWeaponOffsets(cg);
        return;
    }

    predicted = &cg->predictedPlayerState;
    weapDef = BG_GetWeaponDef(BG_GetViewmodelWeaponIndex(predicted));
    swayScale = 1.0f;
    remaining = cg->shellshock.startTime + cg->shellshock.duration - cg->time;
    if (remaining > 0) {
        int fadeTime = cg->shellshock.parms->view.fadeTime;
        fraction = remaining < fadeTime ? (float)remaining / (float)fadeTime : 1.0f;
        swayScale = (((fraction * -2.0f + 3.0f) * fraction) * fraction)
                    * (weapDef->swayShellShockScale - 1.0f) + 1.0f;
    }
    BG_CalculateWeaponPosition_Sway(predicted, cg->swayViewAngles, cg->swayOffset,
                                    cg->swayAngles, swayScale, cg->frametime);

    pe = &cg->playerEntity;
    if (BG_IsAimDownSightWeapon(BG_GetViewmodelWeaponIndex(predicted))) {
        if (predicted->fWeaponPosFrac == 1.0f)
            pe->bPositionToADS = 0;
        else if (predicted->fWeaponPosFrac == 0.0f)
            pe->bPositionToADS = 1;
        pe->fLastWeaponPosFrac = predicted->fWeaponPosFrac;
    }

    memset(&hand, 0, sizeof(hand));
    if (predicted->leanf != 0.0f && predicted->fWeaponPosFrac < 1.0f) {
        vec3_t leanAngles = {0.0f, 0.0f, 0.0f};
        float lean = GetLeanFraction(predicted->leanf);
        leanAngles[2] += lean * -2.0f;
        fraction = ((1.0f - predicted->fWeaponPosFrac) * lean) * 1.6f;
        AngleVectors(leanAngles, NULL, right, NULL);
        CG_Madd(hand.origin, right, fraction);
    }

    weapDef = BG_GetWeaponDef(BG_GetViewmodelWeaponIndex(predicted));
    if (predicted->eFlags & 8) {
        minSpeed = weapDef->fProneMoveMinSpeed + CG_DvarValue(imp_cg_gun_move_minspeed);
        move = weapDef->vProneMove;
    } else if (predicted->eFlags & 4) {
        minSpeed = weapDef->fDuckedMoveMinSpeed + CG_DvarValue(imp_cg_gun_move_minspeed);
        move = weapDef->vDuckedMove;
    } else {
        minSpeed = weapDef->fStandMoveMinSpeed + CG_DvarValue(imp_cg_gun_move_minspeed);
        move = weapDef->vStandMove;
    }
    if (cg->xyspeed > minSpeed && predicted->weaponstate != 5) {
        fraction = (cg->xyspeed - minSpeed) / ((float)predicted->speed - minSpeed);
        if (!(fraction > 0.0f))
            fraction = 0.0f;
        else if (!(fraction < 1.0f))
            fraction = 1.0f;
        for (i = 0; i < 3; i++)
            target[i] = fraction * move[i];
        target[0] += fraction * CG_DvarValue(imp_cg_gun_move_f);
        target[1] += fraction * CG_DvarValue(imp_cg_gun_move_r);
        target[2] += fraction * CG_DvarValue(imp_cg_gun_move_u);
    } else {
        target[0] = target[1] = target[2] = 0.0f;
    }
    if (predicted->viewHeightTarget == 40 || predicted->viewHeightTarget == 11) {
        stance = predicted->viewHeightTarget == 40 ? weapDef->vDuckedOfs : weapDef->vProneOfs;
        for (i = 0; i < 3; i++)
            target[i] += stance[i];
        target[0] += CG_DvarValue(imp_cg_gun_ofs_f);
        target[1] += CG_DvarValue(imp_cg_gun_ofs_r);
        target[2] += CG_DvarValue(imp_cg_gun_ofs_u);
    }
    for (i = 0; i < 3; i++) {
        float current = pe->vLastMoveOrg[i];
        if (current == target[i])
            continue;
        moveRate = predicted->viewHeightCurrent == 11.0f ? weapDef->fPosProneMoveRate : weapDef->fPosMoveRate;
        delta = (((float)cg->frametime * 0.001f) * (target[i] - current))
                * (moveRate + CG_DvarValue(imp_cg_gun_move_rate));
        if (target[i] > current) {
            step = ((float)cg->frametime * 0.001f) * 0.1f;
            current += step > delta ? step : delta;
            pe->vLastMoveOrg[i] = current > target[i] ? target[i] : current;
        } else {
            step = ((float)cg->frametime * 0.001f) * -0.1f;
            current += step < delta ? step : delta;
            pe->vLastMoveOrg[i] = current > target[i] ? current : target[i];
        }
    }
    fraction = predicted->fWeaponPosFrac;
    for (i = 0; i < 3; i++) {
        if (fraction == 0.0f)
            offset[i] = pe->vLastMoveOrg[i] + 0.0f;
        else if (fraction < 0.5f)
            offset[i] = (fraction * -2.0f + 1.0f) * pe->vLastMoveOrg[i] + 0.0f;
        else
            offset[i] = 0.0f;
        pe->vPositionLastOrg[i] = offset[i];
        offset[i] += hand.origin[i];
    }
    offset[1] -= cg->swayOffset[1];
    offset[2] += cg->swayOffset[2];

    AngleVectors(cg->viewModelAngles, forward, right, up);
    for (i = 0; i < 3; i++)
        hand.origin[i] = cg->viewModelOrigin[i];
    CG_Madd(hand.origin, forward, offset[0]);
    CG_Madd(hand.origin, right, -offset[1]);
    CG_Madd(hand.origin, up, offset[2]);

    elapsed = cg->time - cg->landTime;
    if (elapsed <= 149)
        hand.origin[2] += ((0.25f * cg->landChange) * (float)elapsed) / 150.0f;
    else if (elapsed <= 449)
        hand.origin[2] += ((0.25f * cg->landChange) * (float)(450 - elapsed)) / 300.0f;

    if (BG_IsAimDownSightWeapon(BG_GetViewmodelWeaponIndex(predicted))) {
        fraction = predicted->fWeaponPosFrac;
        if (fraction != 0.0f) {
            cg->gunXOfs = (hand.origin[0] - cg->refdef.vieworg[0]) * fraction;
            cg->gunYOfs = (hand.origin[1] - cg->refdef.vieworg[1]) * fraction;
            cg->gunZOfs = (hand.origin[2] - cg->refdef.vieworg[2]) * fraction;
        } else {
            cg->gunXOfs = cg->gunYOfs = cg->gunZOfs = 0.0f;
        }
    } else {
        cg->gunXOfs = cg->gunYOfs = cg->gunZOfs = 0.0f;
    }
    CG_Madd(hand.origin, cg->viewModelAxis[0], CG_DvarValue(imp_cg_gun_x));
    CG_Madd(hand.origin, cg->viewModelAxis[1], CG_DvarValue(imp_cg_gun_y));
    CG_Madd(hand.origin, cg->viewModelAxis[2], CG_DvarValue(imp_cg_gun_z));
    AnglesToAxis(cg->viewModelAngles, baseAxis);

    ws.ps = ps;
    ws.xyspeed = cg->xyspeed;
    ws.frametime = (float)cg->frametime * 0.001f;
    for (i = 0; i < 3; i++)
        ws.vLastMoveAng[i] = pe->vLastMoveAng[i];
    ws.fLastIdleFactor = pe->fLastIdleFactor;
    ws.time = cg->time - ps->deltaTime;
    ws.damageTime = cg->damageTime ? cg->damageTime - ps->deltaTime : 0;
    ws.v_dmg_pitch = cg->v_dmg_pitch;
    ws.v_dmg_roll = cg->v_dmg_roll;
    for (i = 0; i < 3; i++) {
        ws.vGunOffset[i] = cg->vGunOffset[i];
        ws.vGunSpeed[i] = cg->vGunSpeed[i];
        ws.swayAngles[i] = cg->swayAngles[i];
    }
    ws.weapIdleTime = &cg->weapIdleTime;
    BG_CalculateWeaponAngles(&ws, weaponAngles);
    AnglesToAxis(weaponAngles, weaponAxis);
    MatrixMultiply(weaponAxis, baseAxis, hand.axis);

    weapDef = BG_GetWeaponDef(weaponIndex);
    if (BG_IsAimDownSightWeapon(ps->weapon) && ps->fWeaponPosFrac != 0.0f && !weapDef->overlayReticle) {
        AxisToAngles(hand.axis, weaponAngles);
        cg->gunPitch = AngleNormalize360(weaponAngles[0]);
        cg->gunYaw = AngleNormalize360(weaponAngles[1]);
    } else {
        cg->gunPitch = cg->refdefViewAngles[0];
        cg->gunYaw = cg->refdefViewAngles[1];
    }
    for (i = 0; i < 3; i++) {
        pe->vLastMoveAng[i] = ws.vLastMoveAng[i];
        cg->vGunOffset[i] = ws.vGunOffset[i];
        cg->vGunSpeed[i] = ws.vGunSpeed[i];
    }
    pe->fLastIdleFactor = ws.fLastIdleFactor;
    hand.renderFxFlags = 0xc;
    {
        static int vwTrace;
        if (vwTrace < 8) {
            if (COD2_DEBUG_ENV("DBGSPAM"))
                fprintf(stderr, "[viewmodel] AddViewWeapon: drawGun=%d weaponIdx=%d pm_type=%d eFlags=0x%x thirdPerson=%d org=(%.0f,%.0f,%.0f)\n",
                        drawGun, weaponIndex, ps->pm_type, ps->eFlags,
                        cg->renderingThirdPerson, cg->refdef.vieworg[0], cg->refdef.vieworg[1], cg->refdef.vieworg[2]);
            ++vwTrace;
        }
    }
    CG_AddPlayerWeapon(&hand, ps, &cg->predictedPlayerEntity, drawGun);
}
#else
void CG_AddViewWeapon(playerState_t *ps)
{
    playerState_t *playerState;
    GfxEntity hand;
    vec3_t weaponAngles;
    vec3_t weaponAxis[3];
    vec3_t finalAxis[3];
    weaponState_t ws;
    int weaponIndex;
    qboolean drawGun;
    float zoom;

    playerState = ps;

    if (playerState->pm_type == 4 || playerState->pm_type == 5)
        return;

    if (cg->renderingThirdPerson)
        return;

    drawGun = 0;
    if (!cg->cubemapShot && cg_drawGun->current.enabled && !CG_GetWeapReticleZoom(&zoom))
        drawGun = 1;

    if (cg->shellshock.hasSavedScreen)
        return;

    if (playerState->eFlags & 0x300)
        return;

    weaponIndex = BG_GetViewmodelWeaponIndex(playerState);
#    ifdef VM_TRACE
    {
        static int n;
        if (n++ < 40 || (n % 120) == 0)
            fprintf(stderr, "[vm] AddViewWeapon: pm_type=%d 3rd=%d eFlags=0x%x drawGun=%d weaponIdx=%d cubemap=%d\n",
                    playerState->pm_type, cg->renderingThirdPerson, playerState->eFlags, drawGun, weaponIndex, cg->cubemapShot);
        fflush(stderr);
    }
#    endif
    if (weaponIndex <= 0) {
        CG_ResetViewWeaponOffsets(cg);
        return;
    }

    BG_CalculateWeaponPosition_Sway(playerState, cg->swayViewAngles, cg->swayOffset, cg->swayAngles,
                                    1.0f, cg->frametime);

    memset(&ws, 0, sizeof(ws));
    ws.ps = playerState;
    ws.xyspeed = cg->xyspeed;
    ws.frametime = (float)cg->frametime * 0.001f;
    ws.vLastMoveAng[0] = cg->playerEntity.vLastMoveAng[0];
    ws.vLastMoveAng[1] = cg->playerEntity.vLastMoveAng[1];
    ws.vLastMoveAng[2] = cg->playerEntity.vLastMoveAng[2];
    ws.fLastIdleFactor = cg->playerEntity.fLastIdleFactor;
    ws.time = cg->time - playerState->commandTime;
    ws.damageTime = cg->damageTime;
    ws.v_dmg_pitch = cg->v_dmg_pitch;
    ws.v_dmg_roll = cg->v_dmg_roll;
    ws.vGunOffset[0] = cg->vGunOffset[0];
    ws.vGunOffset[1] = cg->vGunOffset[1];
    ws.vGunOffset[2] = cg->vGunOffset[2];
    ws.vGunSpeed[0] = cg->vGunSpeed[0];
    ws.vGunSpeed[1] = cg->vGunSpeed[1];
    ws.vGunSpeed[2] = cg->vGunSpeed[2];
    ws.swayAngles[0] = cg->swayAngles[0];
    ws.swayAngles[1] = cg->swayAngles[1];
    ws.swayAngles[2] = cg->swayAngles[2];
    ws.weapIdleTime = &cg->weapIdleTime;
    BG_CalculateWeaponAngles(&ws, weaponAngles);

    AnglesToAxis(weaponAngles, weaponAxis);
    MatrixMultiply(weaponAxis, cg->refdef.viewaxis, finalAxis);

    memset(&hand, 0, sizeof(hand));
    hand.renderFxFlags = 0xc;
    AxisCopy(finalAxis, hand.axis);

    hand.origin[0] = cg->refdef.vieworg[0];
    hand.origin[1] = cg->refdef.vieworg[1];
    hand.origin[2] = cg->refdef.vieworg[2];

    CG_Madd(hand.origin, finalAxis[0], cg->swayOffset[0] + cg->vGunOffset[0] + CG_DvarValue(imp_cg_gun_x));
    CG_Madd(hand.origin, finalAxis[1], cg->swayOffset[1] + cg->vGunOffset[1] + CG_DvarValue(imp_cg_gun_y));
    CG_Madd(hand.origin, finalAxis[2], cg->swayOffset[2] + cg->vGunOffset[2] + CG_DvarValue(imp_cg_gun_z));

    if (BG_IsAimDownSightWeapon(weaponIndex) && playerState->fWeaponPosFrac > 0.0f) {
        cg->gunPitch = weaponAngles[0];
        cg->gunYaw = weaponAngles[1];
        cg->gunXOfs = (hand.origin[0] - cg->refdef.vieworg[0]) * playerState->fWeaponPosFrac;
        cg->gunYOfs = (hand.origin[1] - cg->refdef.vieworg[1]) * playerState->fWeaponPosFrac;
        cg->gunZOfs = (hand.origin[2] - cg->refdef.vieworg[2]) * playerState->fWeaponPosFrac;
    } else {
        CG_ResetViewWeaponOffsets(cg);
    }

    {
        static int vwTrace;
        if (vwTrace < 8) {
            if (COD2_DEBUG_ENV("DBGSPAM"))
                fprintf(stderr, "[viewmodel] AddViewWeapon: drawGun=%d weaponIdx=%d pm_type=%d eFlags=0x%x thirdPerson=%d org=(%.0f,%.0f,%.0f)\n",
                        drawGun, weaponIndex, playerState->pm_type, playerState->eFlags,
                        cg->renderingThirdPerson, cg->refdef.vieworg[0], cg->refdef.vieworg[1], cg->refdef.vieworg[2]);
            ++vwTrace;
        }
    }
    CG_AddPlayerWeapon(&hand, playerState, &cg->predictedPlayerEntity, drawGun);
}
#endif

void CG_BulletHitEvent(int sourceEntityNum, vec_t *position, vec_t *normal, vec_t *reflected, int surfType, int event)
{
#if COD2_RECONCILED && defined(COD2_CODX) && COD2_CODX
    CG_Cod2xDebugBullet(sourceEntityNum, position);
#endif
    byte *fxTable;
    snapshot_t *snap;
    snd_alias_list_t *alias;
    void *fxNormal;
    void *fxReflect;
    unsigned int flashTag;
    vec3_t muzzle;
    float tracerChance;

    if (event == 0xb6) {
        alias = cgs->media.bulletHitSmallSound[surfType];
        fxTable = cgs->media.fx ? (byte *)cgs->media.fx->table : NULL;
#if COD2_APPLE_SDK
        fxNormal = fxTable ? ((EffectTemplate **)fxTable)[0 + surfType] : NULL;
#else
        fxNormal = fxTable ? *(void **)(fxTable + surfType * 4) : NULL;
#endif
#if COD2_APPLE_SDK
        fxReflect = fxTable ? ((EffectTemplate **)fxTable)[23 + surfType] : NULL;
#else
        fxReflect = fxTable ? *(void **)(fxTable + 0x5c + surfType * 4) : NULL;
#endif
    } else if (event == 0xb7) {
        alias = cgs->media.bulletHitLargeSound[surfType];
        fxTable = cgs->media.fx ? (byte *)cgs->media.fx->table : NULL;
#if COD2_APPLE_SDK
        fxNormal = fxTable ? ((EffectTemplate **)fxTable)[46 + surfType] : NULL;
#else
        fxNormal = fxTable ? *(void **)(fxTable + 0xb8 + surfType * 4) : NULL;
#endif
#if COD2_APPLE_SDK
        fxReflect = fxTable ? ((EffectTemplate **)fxTable)[69 + surfType] : NULL;
#else
        fxReflect = fxTable ? *(void **)(fxTable + 0x114 + surfType * 4) : NULL;
#endif
    } else {
        alias = cgs->media.shotgunHitSound[surfType];
        fxTable = cgs->media.fx ? (byte *)cgs->media.fx->table : NULL;
#if COD2_APPLE_SDK
        fxNormal = fxTable ? ((EffectTemplate **)fxTable)[92 + surfType] : NULL;
#else
        fxNormal = fxTable ? *(void **)(fxTable + 0x170 + surfType * 4) : NULL;
#endif
#if COD2_APPLE_SDK
        fxReflect = fxTable ? ((EffectTemplate **)fxTable)[115 + surfType] : NULL;
#else
        fxReflect = fxTable ? *(void **)(fxTable + 0x1cc + surfType * 4) : NULL;
#endif
    }

    if (!cg_blood->current.enabled && surfType == 7) {
        fxNormal = cgs->media.fxNoBloodFleshHit;
        fxReflect = 0;
    }

    CG_PlaySoundAlias(0x3fe, position, alias);

    if (fxNormal)
        FX_PlayEffect((EffectTemplate *)fxNormal, position, normal);

    if (fxReflect)
        FX_PlayEffect((EffectTemplate *)fxReflect, position, reflected);

    flashTag = *(unsigned short *)s_barrelTags[0];
    tracerChance = cg_tracerChance->current.value;
    if (tracerChance <= 0.0f)
        return;

    if (!CG_CalcMuzzlePoint(sourceEntityNum, muzzle, flashTag))
        return;

    snap = cg->nextSnap;
    if (!((snap->ps.pm_flags & 0xc00000) && snap->ps.clientNum == sourceEntityNum)) {
#if COD2_RECONCILED
        int randInt = Com_CrtRand();
#else
        int randInt = rand();
#endif
        float randValue;

        if (randInt < 0) {
            unsigned int adjusted = ((unsigned int)randInt >> 1) | (randInt & 1);
            randValue = (float)adjusted * 2.0f;
        } else {
            randValue = (float)randInt;
        }

#if COD2_RECONCILED
        if ((COM_CRT_RAND_MAX + 1.0f) * tracerChance > randValue)
#else
        if (2147483648.0f * tracerChance > randValue)
#endif
            CG_SpawnTracer(muzzle, position);
    }

    CG_WhizbySound(muzzle, position);
}

static float CG_TracerScaleForDistance(float dist, float width, float tracerScale, float minDist, float distRange)
{
    if (minDist != 0.0f)
        dist -= minDist;

    if (dist <= 0.0f)
        return width;

    if (distRange > 0.0f) {
        float scale = (dist / distRange) * tracerScale;

        if (scale < 1.0f)
            scale = 1.0f;
        else if (scale > tracerScale)
            scale = tracerScale;

        return width * scale;
    }

    return width * tracerScale;
}

void CG_DrawTracer(vec_t *start, vec_t *finish)
{
    vec3_t dir;
    vec3_t right;
    vec_t *viewOrg;
    vec_t *viewAxis0;
    vec_t *viewAxis1;
    float forwardDot;
    float rightDot;
    float width;
    float startWidth;
    float finishWidth;
    float tracerScale;
    float tracerScaleMinDist;
    float tracerScaleDistRange;
    GfxWorldVertex verts[4];

    dir[0] = finish[0] - start[0];
    dir[1] = finish[1] - start[1];
    dir[2] = finish[2] - start[2];

    viewOrg = cg->refdef.vieworg;
    viewAxis0 = cg->refdef.viewaxis[1];
    viewAxis1 = cg->refdef.viewaxis[2];

    forwardDot = dir[0] * viewAxis0[0] + dir[1] * viewAxis0[1] + dir[2] * viewAxis0[2];
    rightDot = dir[0] * viewAxis1[0] + dir[1] * viewAxis1[1] + dir[2] * viewAxis1[2];

    right[0] = rightDot * viewAxis0[0] - forwardDot * viewAxis1[0];
    right[1] = rightDot * viewAxis0[1] - forwardDot * viewAxis1[1];
    right[2] = rightDot * viewAxis0[2] - forwardDot * viewAxis1[2];
    Vec3Normalize(right);

    width = cg_tracerWidth->current.value;
    tracerScale = cg_tracerScale->current.value;
    tracerScaleMinDist = cg_tracerScaleMinDist->current.value;
    tracerScaleDistRange = cg_tracerScaleDistRange->current.value;

    if (tracerScale == 1.0f) {
        startWidth = width;
        finishWidth = width;
    } else {
        startWidth = CG_TracerScaleForDistance(Vec3Distance(start, viewOrg), width, tracerScale,
                                               tracerScaleMinDist, tracerScaleDistRange);
        finishWidth = CG_TracerScaleForDistance(Vec3Distance(finish, viewOrg), width, tracerScale,
                                                tracerScaleMinDist, tracerScaleDistRange);
    }

    verts[0].xyz[0] = finish[0] + right[0] * finishWidth;
    verts[0].xyz[1] = finish[1] + right[1] * finishWidth;
    verts[0].xyz[2] = finish[2] + right[2] * finishWidth;
    verts[0].color.packed = 0xffffffff;
    verts[0].texCoord[0] = 1.0f;
    verts[0].texCoord[1] = 1.0f;
    verts[0].lmapCoord[0] = 1.0f;
    verts[0].lmapCoord[1] = 1.0f;

    verts[1].xyz[0] = finish[0] - right[0] * finishWidth;
    verts[1].xyz[1] = finish[1] - right[1] * finishWidth;
    verts[1].xyz[2] = finish[2] - right[2] * finishWidth;
    verts[1].color.packed = 0xffffffff;
    verts[1].texCoord[0] = 1.0f;
    verts[1].texCoord[1] = 0.0f;
    verts[1].lmapCoord[0] = 1.0f;
    verts[1].lmapCoord[1] = 0.0f;

    verts[2].xyz[0] = start[0] - right[0] * startWidth;
    verts[2].xyz[1] = start[1] - right[1] * startWidth;
    verts[2].xyz[2] = start[2] - right[2] * startWidth;
    verts[2].color.packed = 0xffffffff;
    verts[2].texCoord[0] = 0.0f;
    verts[2].texCoord[1] = 0.0f;
    verts[2].lmapCoord[0] = 0.0f;
    verts[2].lmapCoord[1] = 0.0f;

    verts[3].xyz[0] = start[0] + right[0] * startWidth;
    verts[3].xyz[1] = start[1] + right[1] * startWidth;
    verts[3].xyz[2] = start[2] + right[2] * startWidth;
    verts[3].color.packed = 0xffffffff;
    verts[3].texCoord[0] = 0.0f;
    verts[3].texCoord[1] = 1.0f;
    verts[3].lmapCoord[0] = 0.0f;
    verts[3].lmapCoord[1] = 1.0f;

    CL_DefaultVertexFrames(4, verts);

    CL_AddPolyToScene(cgs->media.tracerMaterial, 0x1f, 4, verts);
}

#if COD2_RECONCILED
void CG_WeaponSlot_f(void)
#else
void CG_WeaponSlot_f(qboolean next, qboolean ignoreEmpty)
#endif
{
    int serverTime;
    cg_t *cgTmp;
    int slot;
    int weaponIndex;
    int oldWeaponIndex;
    int oldAltWeaponIndex;

#if !COD2_RECONCILED
    (void)next;
    (void)ignoreEmpty;
#endif

    if (!CG_CanCycleWeapon(&cgTmp, &serverTime))
        return;

    cg->weaponSelectTime = serverTime;

    slot = BG_GetWeaponSlotForName(CG_Argv(1));
    if (!slot)
        slot = atoi(CG_Argv(1));

    if ((unsigned int)(slot - 1) > 1)
        return;

    weaponIndex = (signed char)cg->predictedPlayerState.weaponslots[slot];
    if (!weaponIndex)
        return;

    if (((cg->predictedPlayerState.weapons[weaponIndex >> 5] >> (weaponIndex & 0x1f)) & 1) == 0)
        return;

    oldWeaponIndex = cg->weaponSelect;
    if (oldWeaponIndex == weaponIndex)
        return;

    oldAltWeaponIndex = ((WeaponDef *)BG_GetWeaponDef(oldWeaponIndex))->iAltWeaponIndex;
    cg->weaponSelect = weaponIndex;
    CG_MenuShowNotify(1);

    if (weaponIndex != oldAltWeaponIndex)
        CL_SetADS(0);
}

qboolean CG_SelectFirstWeaponNotInSlot(qboolean bNext, qboolean bIgnoreEmpty)
{
    int weaponIndex;
    int step;

    if (bNext) {
        step = 1;
        weaponIndex = 1;
    } else {
        int n = BG_GetNumWeapons();
        if (n <= 0)
            return 0;
        step = -1;
        weaponIndex = n;
    }

    for (; weaponIndex > 0 && weaponIndex <= BG_GetNumWeapons(); weaponIndex += step) {
        if (!((cg->predictedPlayerState.weapons[weaponIndex >> 5] >> (weaponIndex & 0x1f)) & 1))
            continue;

        if (BG_IsPlayerWeaponInSlot(&cg->predictedPlayerState, weaponIndex, 1))
            continue;

        if (BG_GetStackSlotForWeapon(&cg->predictedPlayerState, weaponIndex, (weapSlot_t)(0)))
            continue;

        if (!BG_DoesWeaponNeedSlot(weaponIndex))
            continue;

        if (bIgnoreEmpty && !BG_WeaponAmmo(&cg->predictedPlayerState, weaponIndex))
            continue;

        cg->weaponSelectTime = cg->time;
        if (cg->weaponSelect != weaponIndex) {
            int oldAlt = ((WeaponDef *)BG_GetWeaponDef(cg->weaponSelect))->iAltWeaponIndex;
            cg->weaponSelect = weaponIndex;
            CG_MenuShowNotify(1);
            if (oldAlt != weaponIndex)
                CL_SetADS(0);
        }
        return 1;
    }

    return 0;
}

static qboolean CG_HasWeapon(cg_t *cg, int weaponIndex)
{
    return ((cg->predictedPlayerState.weapons[weaponIndex >> 5] >> (weaponIndex & 0x1f)) & 1) != 0;
}

static int CG_WeaponInSlot(cg_t *cg, int slot)
{
    return (signed char)cg->predictedPlayerState.weaponslots[slot];
}

static int CG_StepWeaponSlot(int slot, int step)
{
    slot += step;
    if (slot < 1)
        return 2;
    if (slot > 2)
        return 1;
    return slot;
}

static inline __attribute__((always_inline)) qboolean CG_SelectWeaponFromSlots(qboolean bNext, qboolean bIgnoreEmpty)
{
    playerState_t *ps;
    int step;
    int slot;

    step = bNext ? 1 : -1;
    slot = bNext ? 1 : 2;

    for (; slot >= 1 && slot <= 2; slot += step) {
        int weaponIndex;

        ps = &cg->predictedPlayerState;
        weaponIndex = CG_WeaponInSlot(cg, slot);
        if (!weaponIndex)
            continue;

        if (bIgnoreEmpty && !BG_WeaponAmmo(ps, weaponIndex))
            continue;

        CG_SelectWeaponIndex_core(weaponIndex);
        return 1;
    }

    return 0;
}

static inline __attribute__((always_inline)) qboolean CG_SelectOtherWeaponSlot(cg_t *cg, playerState_t *ps, int currentSlot, int step, int loopedSlot, qboolean bIgnoreEmpty)
{
    int slot;

    slot = currentSlot;
    for (;;) {
        int weaponIndex;

        slot = CG_StepWeaponSlot(slot, step);
        if (slot == loopedSlot)
            return 0;

        weaponIndex = CG_WeaponInSlot(cg, slot);
        if (!weaponIndex)
            continue;

        if (bIgnoreEmpty && !BG_WeaponAmmo(ps, weaponIndex))
            continue;

        CG_SelectWeaponIndex_core(weaponIndex);
        return 1;
    }
}

static inline __attribute__((always_inline)) qboolean CG_SelectNextNonSlotWeapon(qboolean bNext, qboolean bIgnoreEmpty)
{
    playerState_t *ps;
    int numWeapons;
    int step;
    int loopedWeapon;
    int currentWeapon;
    int weaponIndex;

    ps = &cg->predictedPlayerState;
    numWeapons = BG_GetNumWeapons();
    if (numWeapons <= 0)
        return 0;

    step = bNext ? 1 : -1;
    loopedWeapon = bNext ? 1 : numWeapons;
    currentWeapon = cg->weaponSelect;
    weaponIndex = currentWeapon;

    for (;;) {
        weaponIndex = ((weaponIndex + step + numWeapons - 1) % numWeapons) + 1;
        if (weaponIndex == loopedWeapon)
            return 0;

        ps = &cg->predictedPlayerState;

        if (!CG_HasWeapon(cg, weaponIndex))
            continue;

        if (BG_IsPlayerWeaponAnAlt(weaponIndex, currentWeapon))
            continue;

        if (BG_IsPlayerWeaponInSlot(ps, weaponIndex, 1))
            continue;

        if (BG_GetStackSlotForWeapon(ps, weaponIndex, (weapSlot_t)(0)))
            continue;

        if (bIgnoreEmpty && !BG_WeaponAmmo(ps, weaponIndex))
            continue;

        if (!BG_DoesWeaponNeedSlot(weaponIndex))
            continue;

        CG_SelectWeaponIndex_core(weaponIndex);
        return 1;
    }
}

void CG_CycleWeap(qboolean bNext, qboolean bIgnoreEmpty)
{
    snapshot_t *snap;
    playerState_t *ps;
    int currentWeapon;
    int currentSlot;
    int step;

    snap = cg->nextSnap;
    if (!snap)
        return;

    if ((((byte *)&snap->ps.pm_flags)[2] & 0x80) == 0)
        return;

    ps = &cg->predictedPlayerState;
    currentWeapon = cg->weaponSelect;
    step = bNext ? 1 : -1;

    currentSlot = BG_IsPlayerWeaponInSlot(ps, currentWeapon, 1);
    if (!currentSlot)
        currentSlot = BG_GetStackSlotForWeapon(ps, currentWeapon, (weapSlot_t)(0));

    if (currentSlot) {
        if (CG_SelectOtherWeaponSlot(cg, ps, currentSlot, step, bNext ? 1 : 2, bIgnoreEmpty))
            return;

        if (CG_SelectFirstWeaponNotInSlot(bNext, bIgnoreEmpty))
            return;

#if COD2_RECONCILED
        CG_SelectWeaponFromSlots(bNext, bIgnoreEmpty);
#else
        if (CG_SelectWeaponFromSlots(bNext, bIgnoreEmpty))
            return;
#endif
    } else {
        if (CG_SelectNextNonSlotWeapon(bNext, bIgnoreEmpty))
            return;

        if (CG_SelectWeaponFromSlots(bNext, bIgnoreEmpty))
            return;

#if COD2_RECONCILED
        CG_SelectFirstWeaponNotInSlot(bNext, bIgnoreEmpty);
#else
        if (CG_SelectFirstWeaponNotInSlot(bNext, bIgnoreEmpty))
            return;
#endif
    }

    currentWeapon = cg->weaponSelect;
    if (currentWeapon && !CG_HasWeapon(cg, currentWeapon))
        CG_SelectWeaponIndex_core(0);
}

void CG_OutOfAmmoChange(void)
{
    playerState_t *ps;
    int currentWeapon;
    WeaponDef *currentDef;
    int i;

    if (!cg->nextSnap)
        return;

    ps = &cg->predictedPlayerState;
    currentWeapon = cg->predictedPlayerState.weapon;
    currentDef = (WeaponDef *)BG_GetWeaponDef(currentWeapon);

    if (currentDef->bSlotStackable) {
        for (i = 1; i <= BG_GetNumWeapons(); i++) {
            WeaponDef *newDef;

            if (!((cg->predictedPlayerState.weapons[i >> 5] >> (i & 0x1f)) & 1))
                continue;

            newDef = (WeaponDef *)BG_GetWeaponDef(i);
            if (!newDef->bSlotStackable)
                continue;

            if (newDef->weapSlot != currentDef->weapSlot)
                continue;

            if (!BG_WeaponAmmo(ps, i))
                continue;

            CG_SelectWeaponIndex_core(i);
            return;
        }
    }

    if (BG_IsPlayerWeaponInSlot(ps, currentWeapon, 1)) {
        for (i = 0; i < 2; i++) {
            int slot = iSlotPreferenceOrder[i];
            int newWeapon = (signed char)cg->predictedPlayerState.weaponslots[slot];

            if (!newWeapon)
                continue;

            if (!BG_WeaponAmmo(ps, newWeapon))
                continue;

            CG_SelectWeaponIndex_core(newWeapon);
            return;
        }
    }

    CG_CycleWeap(1, 1);
}

static inline __attribute__((always_inline)) qboolean CG_CanCycleWeapon(cg_t **cgOut, int *serverTimeOut)
{
    snapshot_t *ps;
    int serverTime;
    const dvar_t *cycleDelay;

    ps = cg->nextSnap;
    if (!ps)
        return 0;

    if (*(short *)&cg->predictedPlayerState.pm_flags < 0)
        return 0;

    if ((((byte *)&ps->ps.pm_flags)[2] & 0x80) == 0)
        return 0;

    serverTime = cg->time;
    cycleDelay = cg_weaponCycleDelay;
    if (serverTime - cg->weaponSelectTime < cycleDelay->current.integer)
        return 0;

    *cgOut = cg;
    *serverTimeOut = serverTime;
    return 1;
}

void CG_PrevWeapon_f(void)
{
    int serverTime;
    cg_t *cgTmp;

    if (CG_ScoreboardDisplayed()) {
        CG_ScrollScoreboardDown();
        return;
    }

    if (!CG_CanCycleWeapon(&cgTmp, &serverTime))
        return;

    cg->weaponSelectTime = serverTime;
    CG_CycleWeap(0, 0);
}

void CG_NextWeapon_f(void)
{
    int serverTime;
    cg_t *cgTmp;

    if (CG_ScoreboardDisplayed()) {
        CG_ScrollScoreboardUp();
        return;
    }

    if (!CG_CanCycleWeapon(&cgTmp, &serverTime))
        return;

    cg->weaponSelectTime = serverTime;
    CG_CycleWeap(1, 0);
}

static inline __attribute__((always_inline)) void CG_SetWeaponXAnimWeights(struct XAnimTree_s *tree, weaponInfo_t *weapInfo, int activeAnim)
{
    int i;

    for (i = 1; i < 0x15; i++) {
        float rate = weapInfo->viewModelAnimRates[i];

        if (i == activeAnim)
            XAnimSetGoalWeight(tree, i, 1.0f, 0.0f, rate, 0, 1, 1);
        else
            XAnimSetGoalWeight(tree, i, 0.0f, 0.0f, rate, 0, 0, 0);
    }
}

void CG_WeaponRunXModelAnims(playerState_t *ps, weaponInfo_t *weapInfo)
{
    static const int weapAnimToXAnim[20] = {
        0, 1, 3, 5, 6, 18, 19, 20, 7, 13,
        12, 8, 9, 10, 11, 15, 14, 17, 16, 4
    };
    byte *psBytes;
    WeaponDef *weapDef;
    struct XAnimTree_s *pAnimTree;
    int weaponIndex;
    int weapAnim;
    int maskedAnim;
    int activeAnim;
    int flags;
    qboolean adsIn;

    psBytes = (byte *)ps;
    pAnimTree = DObjGetTree(weapInfo->viewModelDObj);
    weaponIndex = BG_GetViewmodelWeaponIndex(ps);
    weapDef = (WeaponDef *)BG_GetWeaponDef(weaponIndex);

    flags = ((playerState_t *)psBytes)->pm_flags;
    adsIn = (flags & 0x40) && !(flags & 0x10);
#if COD2_RECONCILED
    if (ps->weaponstate == 5 && ps->weaponTime > weapDef->iPositionReloadTransTime)
        adsIn = 0;
#endif
    if (weapDef->bADSPositionInfo)
        CG_PlayADSAnim(weaponIndex, pAnimTree, adsIn ? 0x15 : 0x16);

    weapAnim = ((playerState_t *)psBytes)->weapAnim;
    if (weapAnim == weapInfo->iPrevAnim)
        return;

    maskedAnim = weapAnim & ~0x200;
    if (maskedAnim == 0) {
        int i;
        int clip;

        for (i = 1; i < 0x15; i++) {
            if (!XAnimHasFinished(pAnimTree, i)) {
                weapInfo->iPrevAnim = -1;
                return;
            }
        }

        clip = BG_ClipForWeapon(weaponIndex);
        activeAnim = *(int *)(((char *)psBytes + offsetof(playerState_t, ammoclip[0])) + clip * 4) ? 1 : 2;
#if COD2_RECONCILED
    } else if ((unsigned int)maskedAnim <= 0x13) {
#else
    } else if (maskedAnim <= 0x13) {
#endif
        activeAnim = weapAnimToXAnim[maskedAnim];
    } else {
        activeAnim = 1;
    }

    CG_SetWeaponXAnimWeights(pAnimTree, &cg_weaponsArray[weaponIndex], activeAnim);

#if COD2_RECONCILED
    if ((unsigned int)maskedAnim > 0x13)
#else
    if (maskedAnim > 0x13)
#endif
        Com_Printf("CG_WeaponRunXModelAnims: Unknown weapon animation %i\n", maskedAnim);

    weapInfo->iPrevAnim = weapAnim;
}

static inline __attribute__((always_inline)) void CG_ResetViewWeaponAnimTree(byte *psBytes, int weaponNum, weaponInfo_t *weapInfo)
{
    struct XAnimTree_s *tree;
    int clip;
    int activeAnim;

    tree = DObjGetTree(weapInfo->viewModelDObj);
    XAnimClearTreeGoalWeights(tree, 0, 0);
    XAnimSetGoalWeight(tree, 0, 1.0f, 0.0f, weapInfo->viewModelAnimRates[0], 0, 1, 0);

    clip = BG_ClipForWeapon(weaponNum);
    activeAnim = *(int *)(((char *)psBytes + offsetof(playerState_t, ammoclip[0])) + clip * 4) ? 1 : 2;
    CG_SetWeaponXAnimWeights(tree, weapInfo, activeAnim);
}

#if COD2_RECONCILED && !defined(DEDICATED)
/* What the weapons in hand are doing. Which movement one starts depends on the one it had last, and the view can
 * hang on it, so a place in a recording has it too. */
void CG_KeepViewWeapons(viewWeapon_t *to)
{
    for (int weapon = 1; weapon < VIEW_WEAPONS; ++weapon) {
        const weaponInfo_t *info = &cg_weaponsArray[weapon];
        struct XAnimTree_s *tree;

        to[weapon] = (viewWeapon_t){ .last = -1, .playing = 1 }; /* as it is loaded */
        if (weapon > BG_GetNumWeapons() || !info->viewModelDObj)
            continue;
        tree = DObjGetTree(info->viewModelDObj);
        to[weapon].last = (short)info->iPrevAnim;
        for (int i = 1; i < 0x15; ++i)
            if (XAnimGetWeight(tree, i) == 1.0f) {
                to[weapon].playing = (short)i;
                to[weapon].time = XAnimGetTime(tree, i);
            }
    }
}

void CG_ReturnToViewWeapons(const viewWeapon_t *from)
{
    for (int weapon = 1; weapon < VIEW_WEAPONS && weapon <= BG_GetNumWeapons(); ++weapon) {
        weaponInfo_t *info = &cg_weaponsArray[weapon];
        struct XAnimTree_s *tree;

        if (!info->viewModelDObj)
            continue;
        tree = DObjGetTree(info->viewModelDObj);
        XAnimClearTreeGoalWeights(tree, 0, 0);
        XAnimSetGoalWeight(tree, 0, 1.0f, 0.0f, info->viewModelAnimRates[0], 0, 1, 0);
        CG_SetWeaponXAnimWeights(tree, info, from[weapon].playing);
        XAnimSetTime(tree, from[weapon].playing, from[weapon].time);
        info->iPrevAnim = from[weapon].last;
    }
}

/* A snapshot that is only read takes them on as a frame does, without their sounds. */
void CG_SkipViewWeapons(playerState_t *ps, int msec)
{
    const int weapon = BG_GetViewmodelWeaponIndex(ps);
    weaponInfo_t *info;

    if (ps->pm_type > 5) {
        for (int i = 1; i <= BG_GetNumWeapons(); ++i) {
            const int still = ps->ammoclip[BG_ClipForWeapon(i)] ? 1 : 2;
            info = &cg_weaponsArray[i];
            if (!info->viewModelDObj)
                continue;
            if (XAnimGetWeight(DObjGetTree(info->viewModelDObj), still) != 1.0f ||
                XAnimGetTime(DObjGetTree(info->viewModelDObj), still) != 0.0f)
                CG_ResetViewWeaponAnimTree((byte *)ps, i, info);
        }
        return;
    }
    info = &cg_weaponsArray[weapon];
    if (weapon <= 0 || !info->viewModelDObj)
        return;
    CG_WeaponRunXModelAnims(ps, info);
    DObjUpdateClientInfo(info->viewModelDObj, (float)msec * 0.001f);
}
#endif

static inline __attribute__((always_inline)) void CG_PlayViewWeaponNotetrackSounds(weaponInfo_t *weapInfo)
{
    XAnimNotify *notifyList;
    int notifyCount;
    int i;

    notifyCount = DObjGetClientNotifyList(&notifyList);
    if (notifyCount <= 0)
        return;

#if COD2_RECONCILED
    snd_alias_list_t *aliasList = 0;
#endif
    for (i = 0; i < notifyCount; i++) {
#if !COD2_RECONCILED
        snd_alias_list_t *aliasList = 0;
#endif
        const char *name = notifyList[i].name;

        if (!stricmp(name, "noteTrackSoundA"))
            aliasList = weapInfo->noteTrackSound[0];
        else if (!stricmp(name, "noteTrackSoundB"))
            aliasList = weapInfo->noteTrackSound[1];
        else if (!stricmp(name, "noteTrackSoundC"))
            aliasList = weapInfo->noteTrackSound[2];
        else if (!stricmp(name, "noteTrackSoundD"))
            aliasList = weapInfo->noteTrackSound[3];

        if (aliasList)
            CG_PlayClientSoundAlias(aliasList);
    }
}

void CG_UpdateViewWeaponAnim(playerState_t *ps)
{
    byte *psBytes;
    weaponInfo_t *weapInfoBase;
    weaponInfo_t *weapInfo;
    struct DObj_s *obj;
    int weaponIndex;
    int weaponNum;
    int partBits[4];

    psBytes = (byte *)ps;

    if (*(int *)(psBytes + 4) > 5) {
        for (weaponNum = 1; weaponNum <= BG_GetNumWeapons(); weaponNum++) {
            weapInfo = &cg_weaponsArray[weaponNum];
            if (weapInfo->viewModelDObj)
                CG_ResetViewWeaponAnimTree(psBytes, weaponNum, weapInfo);
        }
        return;
    }

    weaponIndex = BG_GetViewmodelWeaponIndex(ps);
    if (weaponIndex <= 0)
        return;

    CG_RegisterWeapon(weaponIndex);
    weapInfoBase = cg_weaponsArray;
    weapInfo = &weapInfoBase[weaponIndex];
    CG_WeaponRunXModelAnims(ps, weapInfo);

    obj = weapInfo->viewModelDObj;
    DObjUpdateClientInfo(obj, (float)cg->frametime * 0.0010000000474974513f);

    partBits[0] = -1;
    partBits[1] = -1;
    partBits[2] = -1;
    partBits[3] = -1;

    if (!CL_DObjCreateSkelForBones(obj, partBits, 0)) {
        DObjCalcAnim(obj, partBits);
        DObjCalcSkel(obj, partBits);
    }

    weaponIndex = BG_GetViewmodelWeaponIndex(&cg->predictedPlayerState);
    if (!weaponIndex)
        return;

    weapInfo = &weapInfoBase[weaponIndex];
    CG_PlayViewWeaponNotetrackSounds(weapInfo);
}
