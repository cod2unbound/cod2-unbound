#if defined(COD2_X64)
#include "PC/qcommon/port_debug.h"
#if defined(COD2_CODX) && COD2_CODX
#include "../qcommon/cod2x.h"
#include "../qcommon/cod2x_features.h"
#endif
#endif
#include "common_types.h"
#include "PC/client_mp/cl_demo_seek.h"
#include "imports.h"
#include "headers/PC/cgame_mp/cg_local.h"
#include "bytematch.h"
#if COD2_RECONCILED && defined(COD2_CODX) && COD2_CODX
#include "../qcommon/cod2x.h"
#include "../qcommon/cod2x_features.h"
#endif
#if defined(COD2_X64) && defined(__APPLE__) && defined(__aarch64__)
#include <stdlib.h>
#endif
extern const dvar_t *cg_debugEvents;
extern const dvar_t *cg_footsteps;
extern const dvar_t *bg_fallDamageMinHeight;
extern const dvar_t *bg_fallDamageMaxHeight;
extern const dvar_t *cg_nopredict;
extern const dvar_t *cg_synchronousClients;

extern char **cg_uiglob;
extern void *imp_eventnames;

extern void Com_Printf(const char *msg, ...);
extern void Com_DPrintf(const char *msg, ...);
extern void Com_Error(errorParm_t code, const char *fmt, ...);
extern WeaponDef * BG_GetWeaponDef(int iWeapon);
extern int BG_GetNumWeapons(void);
extern int BG_WeaponIsClipOnly(int weapon);
extern void CG_WrongServerNumber(const char *what, int number);
extern int CG_PlayEntitySoundAlias(int entitynum, snd_alias_list_t *aliasList);   /* param 2 is a sound-alias ptr, not int (callers pass cgs->media.* which are snd_alias_list_t*) */
extern int CG_PlaySoundAlias(int entNum, const vec_t *origin, snd_alias_list_t *aliasList);
extern int CG_PlaySoundAliasByName(int entNum, const vec_t *origin, const char *aliasName);
extern int CG_PlaySoundAliasAsMasterByName(int entNum, const vec_t *origin, const char *aliasName);
extern void CG_FireWeapon(centity_t *cent, int weaponId, int hand);
extern void CG_EjectWeaponBrass(entityState_t *es, int weaponId);
extern void CG_PrepOffHand(entityState_t *es, int weaponId, int eventParm);
extern void CG_UseOffHand(centity_t *cent, int weaponId, int eventParm);
extern void CG_SetEquippedOffHand(int weaponId);
extern void CG_SelectWeaponIndex(int weaponId);
extern void CG_OutOfAmmoChange(void);
extern void CG_SwitchOffHandCmd(void);
extern void CG_MenuShowNotify(int val);

extern void CG_StartShakeCamera(float scale, int duration, const vec_t *src, float radius);
extern void CG_BulletHitEvent(int sourceEntityNum, vec_t *start, vec_t *position, vec_t *normal, int surfType, int event);
extern void CG_BulletHitClientEvent(int sourceEntityNum, vec_t *position, int surfType, int event);
extern void CG_CompassAddWeaponPingInfo(centity_t *cent, const vec_t *origin, int msec);
extern void CG_PriorityCenterPrint(const char *msg, float scale, int priority);
extern void CL_DeathMessagePrint(const char *attackerName, const float *attackerColor,
                                 const char *targetName, const float *victimColor,
                                 const char *iconShader, float iconWidth, float iconHeight,
                                 const float *iconColor, int iconHorzFlip);
extern void CG_DrawScoreboard_GetTeamColor(int team, vec_t *color);
extern void CL_SetADS(int val);
extern void CG_CalcEntityLerpPositions(centity_t *cent);
extern void CG_CheckOpenWaitingScriptMenu(void);
extern void ByteToDir(int dirByte, float *dir);
extern void AngleVectors(const vec_t *angles, vec_t *forward, vec_t *right, vec_t *up);
extern void FX_PlayEffect(EffectTemplate *effect, const vec_t *origin, const vec_t *forward);
#if COD2_SYSTEM_SDK
extern void FX_PlayOrientedEffect(EffectTemplate *effect, const vec_t *origin, const vec_t *forward, const vec_t *up);
#endif
extern void FX_PlayEntityEffect(EffectTemplate *fx, const vec_t *org, vec3_t *axis, const FxBoltInfo *bolt);
extern void FX_WarpTime(int time);
extern int FX_GetBoneIndex(int modelIndex, unsigned int boneName);
extern const char *CL_GetConfigString(int index);
extern unsigned int SL_GetString(const char *str, unsigned int user);
extern void Scr_SetString(scr_string_t *str, unsigned int a2);
extern void I_strncpyz(char *dest, const char *src, int destsize);
extern void I_strncat(char *dest, int maxlen, const char *src);
extern const char *va(const char *fmt, ...);

#define ES_NUMBER 0x00
#define ES_ETYPE 0x04
#define ES_EFLAGS 0x08
#define ES_APOS_BASE 0x3c
#define ES_TIME 0x54
#define ES_ORIGIN2 0x5c
#define ES_ANGLES2 0x68
#define ES_OTHERENTNUM 0x74
#define ES_ATTACKERENTNUM 0x78
#define ES_SURFTYPE 0x88
#define ES_INDEX 0x8c
#define ES_CLIENTNUM 0x90
#define ES_EVENTPARM 0xa0
#define ES_EVENTSEQ 0xa4
#define ES_WEAPON 0xc8
#define ES_LEANF 0xd4
#define ES_DMGFLAGS 0xd8

#define CENT_NEXTSTATE 0xf0
#define CENT_EVPARM 0x190
#define CENT_EVSEQ 0x194
#define CENT_EVENTS 0x198
#define CENT_EVPARMS 0x1a8
#define CENT_NEXTVALID 0x1e0
#define CENT_PREVEVSEQ 0x1e4
#define CENT_MISCTIME 0x1e8
#define CENT_LERPORIGIN 0x1ec
#define CENT_ETYPE 0xf4

#define CG_CLIENTINFO 0xe0900

#define SNAP_FLAGS 0x18
#define SNAP_PS_CLIENTNUM 0xd8
#define SNAP_PS_WEAPON 0x5a0

#define CGS_SND_FOOTSTEP1_FIRST 0xbeb8
#define CGS_SND_FOOTSTEP1_THIRD 0xbf14
#define CGS_SND_FOOTSTEP2_THIRD 0xbf70
#define CGS_SND_FOOTSTEP2_FIRST 0xbfcc
#define CGS_SND_FOOTSTEP3_FIRST 0xc028
#define CGS_SND_FOOTSTEP3_THIRD 0xc084
#define CGS_SND_SPRINT_FIRST 0xc0e0
#define CGS_SND_SPRINT_THIRD 0xc13c
#define CGS_SND_PRONE_LOOP_3P 0xc198
#define CGS_SND_PRONE_LOOP_1P_NONVIEW 0xc19c
#define CGS_SND_PRONE_LOOP_1P_VIEW 0xc1a0
#define CGS_SND_PRONE_STOP_1P 0xc1a4
#define CGS_SND_WEAPON_PICKUP 0xc1a8
#define CGS_SND_NIGHTVISION_ON 0xc1b8
#define CGS_SND_NIGHTVISION_OFF 0xc1bc
#define CGS_SND_NOAMMO 0xbc84
#define CGS_SND_MELEE_HIT 0xbc88
#define CGS_SND_BULLET_WHIZBY 0xbc90
#define CGS_SND_BULLET_FLESH 0xbcec
#define CGS_SND_GRENADE_BOUNCE 0xbd48
#define CGS_FXLOOKUP 0xc200
#define CGS_FX_CUSTOM 0x5f80
#define CGS_FX_DEATHFX 0x67c0

static const float f_0_01 = 0.009999999776482582f;
static const float f_4_0 = 4.0f;
static const float f_12_0 = 12.0f;
static const float f_24_0 = 24.0f;
static const float f_26_0 = 26.0f;
static const float f_100_0 = 100.0f;
static const float f_0_9 = 0.8999999761581421f;
static const float f_neg16 = -16.0f;
static const float f_1_4 = 1.399999976158142f;
static const float f_2_8 = 2.799999952316284f;

#if COD2_RECONCILED
#define WEAPON_DATA_STRIDE (sizeof(weaponInfo_t) / 4)
#define CG_EVENT_POINTER intptr_t
#else
#define WEAPON_DATA_STRIDE 109
#define CG_EVENT_POINTER int
#endif

static int weaponDataOffset(int weapon)
{
    return weapon * WEAPON_DATA_STRIDE;
}

static char *CG_WeaponInfoBase(void)
{
    return *(char **)imp_cg_weapons;
}

#if COD2_RECONCILED
static EffectTemplate *CG_EventImpactEffect(int type, int surface)
{
    return ((EffectTemplate **)cgs->media.fx->table)[type * 23 + surface];
}
#endif

static char *CG_ItemInfoBase(void)
{
    return *(char **)imp_cg_items;
}

static char *BG_ItemListBase(void)
{
    return (char *)imp_bg_itemlist;
}

static char **CG_EventNames(void)
{
    return (char **)imp_eventnames;
}

static const char *CG_EventName(int event)
{
    return (unsigned int)event < 199 ? CG_EventNames()[event] : "?";
}

/* The sounds and effects of a hit exist for 23 kinds of surface. */
static int CG_EventSurface(int surfType)
{
    if ((unsigned int)surfType < 23)
        return surfType;
    CG_WrongServerNumber("surface", surfType);
    return 0;
}

static qboolean CG_EventWeaponExists(int weapon)
{
    if (weapon >= 0 && weapon <= BG_GetNumWeapons())
        return 1;
    CG_WrongServerNumber("weapon", weapon);
    return 0;
}

void CG_EntityEvent(centity_t *cent, int event);
void CG_CheckEvents(centity_t *cent);

static void PlayProneSound(int entNum, int isFirstPerson, int soundOffset)
{
    snd_alias_list_t *alias = *(snd_alias_list_t **)((char *)cgs + soundOffset);   /* was *(int*) -- truncates the ptr on x64 */
    CG_PlayEntitySoundAlias(entNum, alias);
}

static void CG_Obituary(centity_t *cent)
{
    entityState_t *es = &cent->nextState;
    char *snap;
    float attackerColor[4];
    float victimColor[4];
    float iconColor[4];
    int target;
    int attacker;
    char targetName[34];
    char attackerName[34];
    float iconWidth;
    const char *iconShader;
    int iconHorzFlip;
    char *victimCI;
    char *attackerCI;

    attackerColor[0] = 1.0f;
    attackerColor[1] = 1.0f;
    attackerColor[2] = 1.0f;
    attackerColor[3] = 1.0f;
    victimColor[0] = 1.0f;
    victimColor[1] = 1.0f;
    victimColor[2] = 1.0f;
    victimColor[3] = 1.0f;
    iconColor[0] = 1.0f;
    iconColor[1] = 1.0f;
    iconColor[2] = 1.0f;
    iconColor[3] = 1.0f;

    target = es->otherEntityNum;
    attacker = es->attackerEntityNum;

    int ep = es->eventParm;
    if ((ep & 0x80) == 0 && CG_EventWeaponExists(ep)) {

        char *weapDef = (char *)BG_GetWeaponDef(ep);

        const char *killIcon = ((WeaponDef *)weapDef)->killIcon ;
        if (*killIcon == '\0') {

            iconWidth = f_1_4;
            iconShader = (const char *)"killicondied";
            iconHorzFlip = 0;
        } else {

            iconShader = killIcon;

            int isWideIcon = ((WeaponDef *)weapDef)->wideKillIcon ;
            if (isWideIcon) {
                iconWidth = f_2_8;
            } else {
                iconWidth = f_1_4;
            }

            iconHorzFlip = ((WeaponDef *)weapDef)->flipKillIcon  != 0;
        }
    } else {

        int mod = (ep & 0x80) ? (ep & 0x7f) - 7 : -1;
        if ((unsigned int)mod > 5) {

            iconWidth = f_1_4;
            iconShader = (const char *)"killicondied";
            iconHorzFlip = 0;
        } else {
            switch (mod) {
            case 0:
                iconWidth = f_1_4;
                iconShader = (const char *)"killiconmelee";
                iconHorzFlip = 0;
                break;
            case 1:
                iconWidth = f_1_4;
#if COD2_RECONCILED
                iconShader = (const char *)"killiconheadshot";
#else
                iconShader = (const char *)"killiconcrush";
#endif
                iconHorzFlip = 0;
                break;
            case 2:
                iconWidth = f_1_4;
#if COD2_RECONCILED
                iconShader = (const char *)"killiconcrush";
#else
                iconShader = (const char *)"killiconheadshot";
#endif
                iconHorzFlip = 0;
                break;
#if COD2_RECONCILED
            case 5:
#else
            case 3:
#endif
                iconWidth = f_1_4;
                iconShader = (const char *)"killiconsuicide";
                iconHorzFlip = 0;
                break;
            case 4:
                iconWidth = f_1_4;
                iconShader = (const char *)"killiconfalling";
                iconHorzFlip = 0;
                break;
            default:
                iconWidth = f_1_4;
                iconShader = (const char *)"killicondied";
                iconHorzFlip = 0;
                break;
            }
        }
    }

    if ((unsigned int)target > 63) {

        Com_Error(ERR_DROP, (const char *)"\x15"
                                   "CG_Obituary: target out of range");
    }

    {
        int tgt = target;
        int tgtOff = tgt * (1 + (tgt * 5 * 16 - tgt * 5) * 2);

    }
    {
#if COD2_RECONCILED
        char *clientInfoBase = (char *)&cg->bgs.clientinfo[target];
        victimCI = clientInfoBase;
#else
        char *clientInfoBase = (char *)cg + CG_CLIENTINFO + target * 1208;
        victimCI = ((char *)clientInfoBase + offsetof(clientInfo_t, name[8]));
#endif

        if (((clientInfo_t *)clientInfoBase)->infoValid == 0)
            return;

#if COD2_RECONCILED
        I_strncpyz(targetName, ((clientInfo_t *)clientInfoBase)->name, 0x20);
#else
        I_strncpyz(targetName, ((char *)clientInfoBase + offsetof(clientInfo_t, name[20])), 0x20);
#endif

        I_strncat(targetName, 0x22, (const char *)"^7");
#if COD2_RECONCILED && defined(COD2_CODX) && COD2_CODX
        /* CoD2x text.cpp: player names are coloured only on the scoreboard. */
        if (Cod2x_TextEnabled())
            SV_Cod2xStripTextCodes(targetName, targetName, 0x22);
#endif

#if COD2_RECONCILED
        CG_DrawScoreboard_GetTeamColor(((clientInfo_t *)victimCI)->oldteam, victimColor);
#else
        CG_DrawScoreboard_GetTeamColor(*(int *)(((char *)victimCI + offsetof(clientInfo_t, oldteam)) - 0x14), victimColor);
#endif

        int localClient = cg->clientNum;
#if COD2_RECONCILED
        char *localCI = (char *)&cg->bgs.clientinfo[localClient];
#else
        char *localCI = (char *)cg + CG_CLIENTINFO + localClient * 1208;
#endif
        if (((clientInfo_t *)localCI)->infoValid == 0)
            return;
    }

    if ((unsigned int)attacker <= 63) {

#if COD2_RECONCILED
        char *atkInfoBase = (char *)&cg->bgs.clientinfo[attacker];
        attackerCI = atkInfoBase;
#else
        char *atkInfoBase = (char *)cg + CG_CLIENTINFO + attacker * 1208;
        attackerCI = ((char *)atkInfoBase + offsetof(clientInfo_t, name[8]));
#endif

        if (((clientInfo_t *)atkInfoBase)->infoValid == 0)
            return;

#if COD2_RECONCILED
        I_strncpyz(attackerName, ((clientInfo_t *)atkInfoBase)->name, 0x20);
#else
        I_strncpyz(attackerName, ((char *)atkInfoBase + offsetof(clientInfo_t, name[20])), 0x20);
#endif

        I_strncat(attackerName, 0x22, (const char *)"^7");
#if COD2_RECONCILED && defined(COD2_CODX) && COD2_CODX
        if (Cod2x_TextEnabled())
            SV_Cod2xStripTextCodes(attackerName, attackerName, 0x22);
#endif

#if COD2_RECONCILED
        CG_DrawScoreboard_GetTeamColor(((clientInfo_t *)attackerCI)->oldteam, attackerColor);
#else
        CG_DrawScoreboard_GetTeamColor(*(int *)(((char *)attackerCI + offsetof(clientInfo_t, oldteam)) - 0x14), attackerColor);
#endif

        snap = (char *)cg->nextSnap;
        if (target == *(int *)(snap + SNAP_PS_CLIENTNUM)) {

            I_strncpyz(cg->killerName, attackerName, 0x20);
        }
    } else {

        attackerName[0] = '\0';
        attacker = 0x3fe;
        attackerCI = (char *)0;
    }

    if (attacker == target) {

        attackerName[0] = '\0';
    } else {

        snap = (char *)cg->nextSnap;
        int localClientNum = *(int *)(snap + SNAP_PS_CLIENTNUM);

        if (attacker == localClientNum) {

            if (attackerCI != (char *)0) {
#if COD2_RECONCILED
                int atkTeam = ((clientInfo_t *)attackerCI)->oldteam;
                if (atkTeam != 0 && atkTeam == ((clientInfo_t *)victimCI)->oldteam) {
#else
                int atkTeam = *(int *)(((char *)attackerCI + offsetof(clientInfo_t, oldteam)) - 0x14);
                if (atkTeam != 0 && atkTeam == *(int *)(((char *)victimCI + offsetof(clientInfo_t, oldteam)) - 0x14)) {
#endif

                    const char *msg = va((const char *)"CGAME_YOUKILLED\x15^1&&2^7 %s\x14%s", targetName, (const char *)"CGAME_TEAMMATE");

                    if (cg->inKillCam == 0) {
                        CG_PriorityCenterPrint(msg, 9.6f, 1);
                    }
                } else {

                    const char *msg = va((const char *)"CGAME_YOUKILLED\x15%s", targetName);
                    if (cg->inKillCam == 0) {
                        CG_PriorityCenterPrint(msg, 9.6f, 1);
                    }
                }
            } else {
                const char *msg = va((const char *)"CGAME_YOUKILLED\x15%s", targetName);
                if (cg->inKillCam == 0) {
                    CG_PriorityCenterPrint(msg, 9.6f, 1);
                }
            }
#if COD2_RECONCILED
        } else if (target == localClientNum && attackerCI != NULL) {
#else
        } else if (target == localClientNum) {
#endif

            if (attackerCI != (char *)0) {
#if COD2_RECONCILED
                int atkTeam = ((clientInfo_t *)attackerCI)->oldteam;
                if (atkTeam != 0 && atkTeam == ((clientInfo_t *)victimCI)->oldteam) {
#else
                int atkTeam = *(int *)(((char *)attackerCI + offsetof(clientInfo_t, oldteam)) - 0x14);
                if (atkTeam != 0 && atkTeam == *(int *)(((char *)victimCI + offsetof(clientInfo_t, oldteam)) - 0x14)) {
#endif

                    const char *msg = va((const char *)"CGAME_YOUWEREKILLED\x15^1&&2^7 %s\x14%s", attackerName, (const char *)"CGAME_TEAMMATE");
                    if (cg->inKillCam == 0) {
                        CG_PriorityCenterPrint(msg, 9.6f, 1);
                    }
                } else {

                    const char *msg = va((const char *)"CGAME_YOUWEREKILLED\x15%s", attackerName);
                    if (cg->inKillCam == 0) {
                        CG_PriorityCenterPrint(msg, 9.6f, 1);
                    }
                }
            } else {
                const char *msg = va((const char *)"CGAME_YOUWEREKILLED\x15%s", attackerName);
                if (cg->inKillCam == 0) {
                    CG_PriorityCenterPrint(msg, 9.6f, 1);
                }
            }
        }
    }

    if (cl_demoSeekStage == DEMO_SEEK_QUIET)
        return;
    if (cg->inKillCam != 0)
        return;

#if COD2_RECONCILED && defined(COD2_CODX) && COD2_CODX
    {
        /* CoD2x text.cpp: when the mod's obituary() sent icons (entity dmgFlags, four shader
           config string indexes), the line shows the weapon's own icon, also for a headshot
           or melee, followed by those icons. */
        extern void CL_DeathMessageExtendedIcons(int extended, const char *const *icons);
        extern int BG_GetNumWeapons(void);
        const char *icons[4] = {NULL, NULL, NULL, NULL};
        int i;
        if (Cod2x_GameVersion() >= 7 && es->dmgFlags) {
            if (es->weapon > 0 && es->weapon <= BG_GetNumWeapons()) {
                WeaponDef *weaponDef = BG_GetWeaponDef(es->weapon);
                if (weaponDef && weaponDef->killIcon && weaponDef->killIcon[0]) {
                    iconShader = weaponDef->killIcon;
                    iconWidth = weaponDef->wideKillIcon ? f_2_8 : f_1_4;
                    iconHorzFlip = weaponDef->flipKillIcon != 0;
                }
            }
            for (i = 0; i < 4; ++i) {
                int shader = (int)(((unsigned int)es->dmgFlags >> (8 * i)) & 0xff);
                icons[i] = shader ? CL_GetConfigString(0x61e + shader) : NULL;
            }
        }
        CL_DeathMessageExtendedIcons(Cod2x_GameVersion() >= 7 && es->dmgFlags != 0, icons);
        CL_DeathMessagePrint(attackerName, attackerColor, targetName,
                             victimColor, iconShader, iconWidth, 1.4f, iconColor, iconHorzFlip);
        CL_DeathMessageExtendedIcons(0, NULL);
    }
#else
    CL_DeathMessagePrint(attackerName, attackerColor, targetName,
                         victimColor, iconShader, iconWidth, 1.4f, iconColor, iconHorzFlip);
#endif
}

void CG_EntityEvent(centity_t *cent, int event)
{
#if defined(COD2_X64) && COD2_X64 && defined(COD2_CODX) && COD2_CODX && !defined(DEDICATED)
    extern void CG_Cod2xHeadEvent(const centity_t *, int);
    CG_Cod2xHeadEvent(cent, event);
#endif
#if defined(COD2_X64) && defined(__APPLE__) && defined(__aarch64__)
    if (COD2_NATIVE_TRACE_ENABLED()) Com_Printf("[combat-event] time=%i entity=%i event=%i weapon=%i parm=%i origin=%.3f,%.3f,%.3f\n",
        cg->time, cent->nextState.number, event, cent->nextState.weapon, cent->nextState.eventParm,
        cent->lerpOrigin[0], cent->lerpOrigin[1], cent->lerpOrigin[2]);
#endif
    entityState_t *es;
    vec_t *position;
    int eventParm;
    int clientNum;
    char isFirstPerson;
    char isViewerFlag;
    int entNum;
    float dir[3];
    float reflect[3];
    float forward[3];
    float up[3];
    char *snap;
    int idx;
    int weapon;

    if (event == 0) {

        if (cg_debugEvents->current.enabled != 0) {

            Com_Printf((const char *)"CG_EntityEvent:ZERO EVENT\n");
        }
        return;
    }

    position = (vec_t *)((char *)cent + CENT_LERPORIGIN);

    es = &cent->nextState;

    eventParm = es->eventParm;

    snap = (char *)cg->nextSnap;
    isFirstPerson = 0;
    isViewerFlag = 0;
    if (*(int *)(snap + SNAP_FLAGS) & 0xc00000) {
        int esNumber = es->number;
        if (esNumber == *(int *)(snap + SNAP_PS_CLIENTNUM)) {
            isFirstPerson = 1;
            isViewerFlag = 1;
        }
    }

    if (cg_debugEvents->current.enabled != 0) {

        Com_Printf((const char *)"ent:%3i  event:%3i ", es->number, event);

        if (cg_debugEvents->current.enabled != 0) {

            Com_Printf((const char *)"CG_EntityEvent:%s\n", CG_EventName(event));
        }
    }

    clientNum = es->clientNum;

    if ((unsigned int)clientNum >= 0x40) {
        clientNum = 0;
    }

    weapon = es->weapon;
    if (weapon != 0) {
        BG_GetWeaponDef(weapon);
    }

    if (event >= 1 && event <= 23) {

        int sndIdx = event - 1;

        if (cg_footsteps->current.enabled != 0) {

            if (isFirstPerson) {

                CG_PlayEntitySoundAlias(es->number,
                                        cgs->media.stepRunSoundPlayer[sndIdx]);
            } else {

                CG_PlayEntitySoundAlias(es->number,
                                        cgs->media.stepRunSound[sndIdx]);
            }
        }

        entNum = es->number;

        if (isViewerFlag) {

            CG_PlayEntitySoundAlias(entNum, cgs->media.runningEquipmentSoundPlayer);
        } else {

            CG_PlayEntitySoundAlias(entNum, cgs->media.runningEquipmentSound);
        }
        return;
    }

    if (event >= 24 && event <= 46) {

        int sndIdx = event - 24;

        if (cg_footsteps->current.enabled != 0) {
            if (isFirstPerson) {

                CG_PlayEntitySoundAlias(es->number,
                                        cgs->media.stepWalkSoundPlayer[sndIdx]);
            } else {

                CG_PlayEntitySoundAlias(es->number,
                                        cgs->media.stepWalkSound[sndIdx]);
            }
        }

        entNum = es->number;

        if (isViewerFlag) {

            CG_PlayEntitySoundAlias(entNum, cgs->media.walkingEquipmentSoundPlayer);
        } else {

            CG_PlayEntitySoundAlias(entNum, cgs->media.walkingEquipmentSound);
        }
        return;
    }

    if (event >= 47 && event <= 69) {

        int sndIdx = event - 47;

        if (cg_footsteps->current.enabled != 0) {
            if (isFirstPerson) {

                CG_PlayEntitySoundAlias(es->number,
                                        cgs->media.stepProneSoundPlayer[sndIdx]);
            } else {

                CG_PlayEntitySoundAlias(es->number,
                                        cgs->media.stepProneSound[sndIdx]);
            }
        }

        entNum = es->number;

        if (isViewerFlag) {

            CG_PlayEntitySoundAlias(entNum, cgs->media.walkingEquipmentSoundPlayer);
        } else {

            CG_PlayEntitySoundAlias(entNum, cgs->media.walkingEquipmentSound);
        }
        return;
    }

    if (event >= 70 && event <= 92) {

        int sndIdx = event - 70;

        if (isFirstPerson) {

            CG_PlayEntitySoundAlias(es->number,
                                    cgs->media.stepRunSoundPlayer[sndIdx]);
        } else {

            CG_PlayEntitySoundAlias(es->number,
                                    cgs->media.stepRunSound[sndIdx]);
        }

        entNum = es->number;

        if (isViewerFlag) {

            CG_PlayEntitySoundAlias(entNum, cgs->media.runningEquipmentSoundPlayer);
        } else {

            CG_PlayEntitySoundAlias(entNum, cgs->media.runningEquipmentSound);
        }
        return;
    }

    if (event >= 93 && event <= 115) {

        int sndIdx = event - 93;

        if (isFirstPerson) {

            CG_PlayEntitySoundAlias(es->number,
                                    cgs->media.landSoundPlayer[sndIdx]);
        } else {

            CG_PlayEntitySoundAlias(es->number,
                                    cgs->media.landSound[sndIdx]);
        }

        if (clientNum == cg->predictedPlayerState.clientNum) {

            float neg = -(float)eventParm;
            cg->landChange = neg;

            cg->landTime = cg->time;
        }
        return;
    }

    if (event >= 116 && event <= 138) {

        int sndIdx = event - 116;

        if (isFirstPerson) {

            CG_PlayEntitySoundAlias(es->number,
                                    cgs->media.landSoundPlayer[sndIdx]);
        } else {

            CG_PlayEntitySoundAlias(es->number,
                                    cgs->media.landSound[sndIdx]);
        }

        CG_PlayEntitySoundAlias(es->number,
                                cgs->media.landDmgSound);

        if (clientNum == cg->predictedPlayerState.clientNum) {

            float ssMinVal = bg_fallDamageMinHeight->current.value;
            float parm = (float)eventParm * f_0_01;
            float ssMaxVal = bg_fallDamageMaxHeight->current.value;
            float delta = ssMaxVal - ssMinVal;
            float shellshock = parm * delta + ssMinVal;

            if (shellshock > f_12_0) {

                float tilt = (shellshock - f_12_0) / f_26_0;
                tilt = tilt * f_4_0 + f_4_0;
                int tiltInt = (int)tilt;

                float tiltVal;
                if (tiltInt > 24) {
                    tiltVal = f_24_0;
                } else if (tiltInt <= 0) {
                    return;
                } else {
                    tiltVal = (float)tiltInt;
                }

                cg->landChange = -tiltVal;

                cg->landTime = cg->time;
            }
        }
        return;
    }

    {
        int jmpIdx = event - 0x8b;
        if ((unsigned int)jmpIdx > 0x3b) {

            Com_Error(ERR_DROP, (const char *)"\x15Unknown event: '%s'", CG_EventName(event));
            return;
        }

        switch (event) {

        case 0x93:
        case 0xa4:
        case 0xa8:
        case 0xa9:
        case 0xaa:
        case 0xab:
        case 0xac:
            return;

        case 0xb2:
        case 0xb8:
        case 0xc0:
        case 0xc1:
            Com_Error(ERR_DROP, (const char *)"\x15Unknown event: '%s'", CG_EventNames()[event]);
            return;

        case 0x8b: {
            CG_PlayEntitySoundAlias(es->number,
                                    cgs->media.foliageMovement);
            return;
        }

        case 0x8c: {
            if (clientNum != cg->predictedPlayerState.clientNum) {

                char **eventNames2 = CG_EventNames();
                Com_DPrintf((const char *)"Event %s just for client %i was sent to other clients\n", eventNames2[0x8c], clientNum);
                return;
            }

            char *ui = *cg_uiglob;
            if (*(int *)(ui + 0xc)  != 0)
                return;

            *(int *)(ui + 0x8)  = 0;
            return;
        }

        case 0x8d: {
            if (clientNum != cg->predictedPlayerState.clientNum) {
                char **eventNames2 = CG_EventNames();
                Com_DPrintf((const char *)"Event %s just for client %i was sent to other clients\n", eventNames2[0x8d], clientNum);
                return;
            }

            char *ui = *cg_uiglob;
            if (*(int *)(ui + 0xc)  != 0)
                return;

            *(int *)(ui + 0x8)  = 1;
            return;
        }

        case 0x8e: {
            if (clientNum != cg->predictedPlayerState.clientNum) {
                char **eventNames2 = CG_EventNames();
                Com_DPrintf((const char *)"Event %s just for client %i was sent to other clients\n", eventNames2[0x8e], clientNum);
                return;
            }

            char *ui = *cg_uiglob;
            if (*(int *)(ui + 0xc)  != 0)
                return;

            *(int *)(ui + 0x8)  = 2;
            return;
        }

        case 0x8f: {
            if (clientNum != cg->predictedPlayerState.clientNum) {
                char **eventNames2 = CG_EventNames();
                Com_DPrintf((const char *)"Event %s just for client %i was sent to other clients\n", eventNames2[0x8f], clientNum);
                return;
            }

            if (cg->demoType != 0)
                return;
            if (cg_nopredict->current.enabled != 0)
                return;
            if (cg_synchronousClients->current.enabled != 0)
                return;

            int cgTime = cg->time;
            int prevTime = cg->stepTime;
            int timeDiff = cgTime - prevTime;
            float viewAngle = 0.0f;

            if (timeDiff <= 99) {

                int remaining = 100 - timeDiff;
                viewAngle = (float)remaining * cg->stepChange;
                viewAngle /= f_100_0;
                viewAngle *= f_0_9;
            }

            int parmAdj = eventParm - 128;
            viewAngle += (float)parmAdj;
            cg->stepChange = viewAngle;

            float curAngle = cg->stepChange;
            if (curAngle > f_24_0) {

                cg->stepChange = 24.0f;
            } else if (curAngle < f_neg16) {

                cg->stepChange = -16.0f;
            }

            cg->stepTime = cg->time;
            return;
        }

        case 0x90:
        case 0x91: {
            int itemIndex = es->eventParm;
            if (itemIndex <= 0)
                return;
            if (itemIndex >= *(int *)imp_bg_numItems)
                return;

            char *itemDefs = CG_ItemInfoBase();
#if defined(COD2_X64)
            char *itemData = (char *)&((itemInfo_t *)itemDefs)[itemIndex];
#else
            char *itemData = itemDefs + itemIndex * 9 * 4;
#endif

            if (event == 0x90) {

                CG_PlayEntitySoundAlias(es->number,
#if defined(COD2_X64)
                                        ((itemInfo_t *)itemData)->pickupSound);
#else
                                        *(snd_alias_list_t **)(itemData + 0x1c) );
#endif
            } else {

                CG_PlayEntitySoundAlias(es->number,
#if defined(COD2_X64)
                                        ((itemInfo_t *)itemData)->ammoPickupSound);
#else
                                        *(snd_alias_list_t **)(itemData + 0x20) );
#endif
            }

            snap = (char *)cg->nextSnap;
            if (!(*(int *)(snap + SNAP_FLAGS) & 0xc00000))
                return;
            if (es->number != *(int *)(snap + SNAP_PS_CLIENTNUM))
                return;

            {
                int itemid = itemIndex;
                char *itemInfoBase = BG_ItemListBase();
#if defined(COD2_X64)
                gitem_t *item = &((gitem_t *)itemInfoBase)[itemid];
                int weapId = item->giTag;
                if (item->giType != IT_WEAPON)
#else
                char *item = itemInfoBase + itemid * (1 + 2 * 5) * 4;
                int weapId = *(int *)(item + 0x20) ;
                if (*(int *)(item + 0x1c)  != 1)
#endif
                    return;

                char *weapDef = (char *)BG_GetWeaponDef(weapId);

                if ((*(int *)&((WeaponDef *)weapDef)->weapClass)  == 9)
                    return;

                if ((*(int *)&((WeaponDef *)weapDef)->offhandClass)  != 0) {

                    if (cg->equippedOffHand != 0)
                        return;

                    CG_SetEquippedOffHand(weapId);
                } else {

                    if (cg->weaponSelect != 0)
                        return;

                    CG_SelectWeaponIndex(weapId);
                }
            }
            return;
        }

        case 0x96:
        {
            if (isFirstPerson) {
                weapon = es->weapon;
                int wepOff = weaponDataOffset(weapon);
                char *wepDefs = CG_WeaponInfoBase();
                char *wepData = wepDefs + wepOff * 4;
                CG_EVENT_POINTER alias = (*(CG_EVENT_POINTER *)&((weaponInfo_t *)wepData)->reloadSoundPlayer) ;
                if (alias != 0) {

                    CG_PlayEntitySoundAlias(es->number, (snd_alias_list_t *)(alias));
                    return;
                }

                alias = (*(CG_EVENT_POINTER *)&((weaponInfo_t *)wepData)->reloadEmptySoundPlayer) ;
                if (alias != 0) {
                    CG_PlayEntitySoundAlias(es->number, (snd_alias_list_t *)(alias));
                    return;
                }
#if COD2_RECONCILED
            }
            {
#else
            } else {
#endif
                weapon = es->weapon;
                int wepOff = weaponDataOffset(weapon);
                char *wepDefs = CG_WeaponInfoBase();
                char *wepData = wepDefs + wepOff * 4;

                CG_EVENT_POINTER alias = (*(CG_EVENT_POINTER *)&((weaponInfo_t *)wepData)->reloadSound) ;
                if (alias != 0) {
                    CG_PlayEntitySoundAlias(es->number, (snd_alias_list_t *)(alias));
                    return;
                }

                alias = (*(CG_EVENT_POINTER *)&((weaponInfo_t *)wepData)->reloadEmptySound) ;
                if (alias != 0) {
                    CG_PlayEntitySoundAlias(es->number, (snd_alias_list_t *)(alias));
                    return;
                }
            }
            return;
        }

        case 0x97:
        {
            if (isFirstPerson) {
                weapon = es->weapon;
                int wepOff = weaponDataOffset(weapon);
                char *wepDefs = CG_WeaponInfoBase();
                char *wepData = wepDefs + wepOff * 4;
                CG_EVENT_POINTER alias = (*(CG_EVENT_POINTER *)&((weaponInfo_t *)wepData)->reloadEmptySoundPlayer) ;
                if (alias != 0) {

                    CG_PlayEntitySoundAlias(es->number, (snd_alias_list_t *)(alias));
                    return;
                }

                alias = (*(CG_EVENT_POINTER *)&((weaponInfo_t *)wepData)->reloadSoundPlayer) ;
                if (alias != 0) {
                    CG_PlayEntitySoundAlias(es->number, (snd_alias_list_t *)(alias));
                    return;
                }
#if COD2_RECONCILED
            }
            {
#else
            } else {
#endif
                weapon = es->weapon;
                int wepOff = weaponDataOffset(weapon);
                char *wepDefs = CG_WeaponInfoBase();
                char *wepData = wepDefs + wepOff * 4;

                CG_EVENT_POINTER alias = (*(CG_EVENT_POINTER *)&((weaponInfo_t *)wepData)->reloadEmptySound) ;
                if (alias != 0) {
                    CG_PlayEntitySoundAlias(es->number, (snd_alias_list_t *)(alias));
                    return;
                }

                alias = (*(CG_EVENT_POINTER *)&((weaponInfo_t *)wepData)->reloadSound) ;
                if (alias != 0) {
                    CG_PlayEntitySoundAlias(es->number, (snd_alias_list_t *)(alias));
                    return;
                }
            }
            return;
        }

        case 0x98:
        {
            if (isFirstPerson) {
                weapon = es->weapon;
                int wepOff = weaponDataOffset(weapon);
                char *wepDefs = CG_WeaponInfoBase();
                char *wepData = wepDefs + wepOff * 4;
                CG_EVENT_POINTER alias = (*(CG_EVENT_POINTER *)&((weaponInfo_t *)wepData)->reloadStartSoundPlayer) ;
                if (alias != 0) {

                    CG_PlayEntitySoundAlias(es->number, (snd_alias_list_t *)(alias));
                    return;
                }

                alias = (*(CG_EVENT_POINTER *)&((weaponInfo_t *)wepData)->reloadStartSound) ;
                if (alias != 0) {
                    CG_PlayEntitySoundAlias(es->number, (snd_alias_list_t *)(alias));
                }
            } else {
                weapon = es->weapon;
                int wepOff = weaponDataOffset(weapon);
                char *wepDefs = CG_WeaponInfoBase();
                char *wepData = wepDefs + wepOff * 4;

#if COD2_RECONCILED
                CG_EVENT_POINTER alias = (*(CG_EVENT_POINTER *)&((weaponInfo_t *)wepData)->reloadStartSound) ;
#else
                CG_EVENT_POINTER alias = (*(CG_EVENT_POINTER *)&((weaponInfo_t *)wepData)->reloadEndSound) ;
#endif
                if (alias != 0) {
                    CG_PlayEntitySoundAlias(es->number, (snd_alias_list_t *)(alias));
                }
            }
            return;
        }

        case 0x99:
        {
            if (isFirstPerson) {
                weapon = es->weapon;
                int wepOff = weaponDataOffset(weapon);
                char *wepDefs = CG_WeaponInfoBase();
                char *wepData = wepDefs + wepOff * 4;
                CG_EVENT_POINTER alias = (*(CG_EVENT_POINTER *)&((weaponInfo_t *)wepData)->reloadEndSoundPlayer) ;
                if (alias != 0) {

                    CG_PlayEntitySoundAlias(es->number, (snd_alias_list_t *)(alias));
                    return;
                }

                alias = (*(CG_EVENT_POINTER *)&((weaponInfo_t *)wepData)->reloadEndSound) ;
                if (alias != 0) {
                    CG_PlayEntitySoundAlias(es->number, (snd_alias_list_t *)(alias));
                }
            } else {
                weapon = es->weapon;
                int wepOff = weaponDataOffset(weapon);
                char *wepDefs = CG_WeaponInfoBase();
                char *wepData = wepDefs + wepOff * 4;

#if COD2_RECONCILED
                CG_EVENT_POINTER alias = (*(CG_EVENT_POINTER *)&((weaponInfo_t *)wepData)->reloadEndSound) ;
#else
                CG_EVENT_POINTER alias = (*(CG_EVENT_POINTER *)&((weaponInfo_t *)wepData)->reloadStartSound) ;
#endif
                if (alias != 0) {
                    CG_PlayEntitySoundAlias(es->number, (snd_alias_list_t *)(alias));
                }
            }
            return;
        }

        case 0x92:
        {
            int w = es->weapon;
            if (!BG_WeaponIsClipOnly(w)) {

                CG_PlayEntitySoundAlias(es->number,
                                        cgs->media.noAmmoSound);
            }

            snap = (char *)cg->nextSnap;
            if (!(*(int *)(snap + SNAP_FLAGS) & 0xc00000))
                return;
            if (es->number != *(int *)(snap + SNAP_PS_CLIENTNUM))
                return;

            CG_OutOfAmmoChange();
            return;
        }

        case 0x94:
        {
            snap = (char *)cg->nextSnap;
            if (!(*(int *)(snap + SNAP_FLAGS) & 0xc00000))
                return;
            if (es->number != *(int *)(snap + SNAP_PS_CLIENTNUM))
                return;

            CG_MenuShowNotify(4);

            CG_SwitchOffHandCmd();
            return;
        }

        case 0x95:
        {
            snap = (char *)cg->nextSnap;
            if (!(*(int *)(snap + SNAP_FLAGS) & 0xc00000))
                return;
            if (es->number != *(int *)(snap + SNAP_PS_CLIENTNUM))
                return;

            CL_SetADS(0);
            return;
        }

        case 0x9a:
        {
            weapon = es->weapon;
            int wepOff = weaponDataOffset(weapon);
            char *wepDefs = CG_WeaponInfoBase();
            char *wepData = wepDefs + wepOff * 4;
            CG_EVENT_POINTER alias = (*(CG_EVENT_POINTER *)&((weaponInfo_t *)wepData)->raiseSound) ;
            if (alias != 0) {

                CG_PlayEntitySoundAlias(es->number, (snd_alias_list_t *)(alias));
            }
            return;
        }

        case 0x9b:
        {
            weapon = es->weapon;
            int wepOff = weaponDataOffset(weapon);
            char *wepDefs = CG_WeaponInfoBase();
            char *wepData = wepDefs + wepOff * 4;
            CG_EVENT_POINTER alias = (*(CG_EVENT_POINTER *)&((weaponInfo_t *)wepData)->putawaySound) ;
            if (alias != 0) {

                CG_PlayEntitySoundAlias(es->number, (snd_alias_list_t *)(alias));
            }
            return;
        }

        case 0x9c:
        {
            weapon = es->weapon;
            int wepOff = weaponDataOffset(weapon);
            char *wepDefs = CG_WeaponInfoBase();
            char *wepData = wepDefs + wepOff * 4;
            CG_EVENT_POINTER alias = (*(CG_EVENT_POINTER *)&((weaponInfo_t *)wepData)->altSwitchSound) ;
            if (alias != 0) {

                CG_PlayEntitySoundAlias(es->number, (snd_alias_list_t *)(alias));
            }
            return;
        }

        case 0xb0:
        {

            CG_FireWeapon(cent, 0xb0, 0);

            CG_FireWeapon(cent, 0xb0, 1);
            return;
        }

        case 0xb1:
        {

            CG_FireWeapon(cent, 0xb1, 2);

            CG_FireWeapon(cent, 0xb1, 3);
            return;
        }

        case 0xaf:
        {

            CG_StartShakeCamera(0.05f, 100, (const vec_t *)position, 100.0f);

            CG_FireWeapon(cent, 0xaf, 0);

            {
                int ep = eventParm;
#if defined(COD2_X64)
                char *entData = (char *)&cg_entities[ep];
#else
                int entStride = ep * 16 + ep;
                entStride = ep + entStride * 8;
                char *ents = (char *)cg_entities;
                char *entData = ents + entStride * 4;
#endif

                if (((centity_t *)entData)->nextValid == 0)
                    return;
                if (((centity_t *)entData)->nextState.eType != 1)
                    return;
                snap = (char *)cg->nextSnap;
                int snapWeapon = *(int *)(snap + SNAP_PS_WEAPON) ;
                if (snapWeapon == cent->nextState.number)
                    return;

                CG_CompassAddWeaponPingInfo((centity_t *)entData, position, 50);
            }
            return;
        }

        case 0x9d:
        {
            weapon = es->weapon;
            int wepOff = weaponDataOffset(weapon);
            char *wepDefs = CG_WeaponInfoBase();
            char *wepData = wepDefs + wepOff * 4;
            CG_EVENT_POINTER alias = (*(CG_EVENT_POINTER *)&((weaponInfo_t *)wepData)->pullbackSound) ;
            if (alias != 0) {

                CG_PlayEntitySoundAlias(es->number, (snd_alias_list_t *)(alias));
            }
            return;
        }

        case 0x9e:
        case 0x9f:
        case 0xa0:
        {

            CG_FireWeapon(cent, event, 0);
            return;
        }

        case 0xa1: {
            if (isFirstPerson) {
                weapon = es->weapon;
                int wepOff = weaponDataOffset(weapon);
                char *wepDefs = CG_WeaponInfoBase();
                char *wepData = wepDefs + wepOff * 4;
                CG_EVENT_POINTER alias = (*(CG_EVENT_POINTER *)&((weaponInfo_t *)wepData)->rechamberSoundPlayer) ;
                if (alias != 0) {

                    CG_PlayEntitySoundAlias(es->number, (snd_alias_list_t *)(alias));
                    return;
                }

                alias = (*(CG_EVENT_POINTER *)&((weaponInfo_t *)wepData)->rechamberSound) ;
                if (alias != 0) {
                    CG_PlayEntitySoundAlias(es->number, (snd_alias_list_t *)(alias));
                }
            } else {
                weapon = es->weapon;
                int wepOff = weaponDataOffset(weapon);
                char *wepDefs = CG_WeaponInfoBase();
                char *wepData = wepDefs + wepOff * 4;
#if COD2_RECONCILED
                CG_EVENT_POINTER alias = (*(CG_EVENT_POINTER *)&((weaponInfo_t *)wepData)->rechamberSound) ;
#else
                CG_EVENT_POINTER alias = (*(CG_EVENT_POINTER *)&((weaponInfo_t *)wepData)->meleeSwipeSound) ;
#endif
                if (alias != 0) {

                    CG_PlayEntitySoundAlias(es->number, (snd_alias_list_t *)(alias));
                }
            }
            return;
        }

        case 0xa2: {

            CG_EjectWeaponBrass(es, 0xa2);
            return;
        }

        case 0xa3: {
            weapon = es->weapon;
            int wepOff = weaponDataOffset(weapon);
            char *wepDefs = CG_WeaponInfoBase();
            char *wepData = wepDefs + wepOff * 4;
            CG_EVENT_POINTER alias = (*(CG_EVENT_POINTER *)&((weaponInfo_t *)wepData)->meleeSwipeSound) ;
            if (alias != 0) {

                CG_PlayEntitySoundAlias(es->number, (snd_alias_list_t *)(alias));
            }
            return;
        }

        case 0xa5:
        {

#if COD2_RECONCILED
            if (!isFirstPerson)
                return;
#endif
            if (CG_EventWeaponExists(es->eventParm))
                CG_PrepOffHand(es, 0xa5, es->eventParm);
            return;
        }

        case 0xa6:
        {

#if COD2_RECONCILED
            if (!isFirstPerson)
                return;
#endif
            if (CG_EventWeaponExists(es->eventParm))
                CG_UseOffHand(cent, 0xa6, es->eventParm);
            return;
        }

        case 0xa7:
        {

            if (!isFirstPerson)
                return;
            if (CG_EventWeaponExists(es->eventParm))
                CG_SetEquippedOffHand(es->eventParm);
            return;
        }

        case 0xad:
        {
            CG_PlayEntitySoundAlias(es->otherEntityNum,
                                    cgs->media.meleeHit);
            return;
        }

        case 0xae:
        {
            CG_PlaySoundAlias(es->otherEntityNum, position,
                              cgs->media.meleeHitOther);
            return;
        }

        case 0xc5:
        {

            dir[0] = 0.0f;
            dir[1] = 0.0f;
            dir[2] = 1.0f;

            CG_PlaySoundAlias(0x3fe, position,
                              cgs->media.grenadeExplodeSound[0]);

            {
#if COD2_RECONCILED
                EffectTemplate *effect = CG_EventImpactEffect(9, 0);
#else
                char *fxLookup = (char *)cgs->media.fx;
                char *fxData = *(char **)(fxLookup + 4);
                EffectTemplate *effect = *(EffectTemplate **)(fxData + 0x33c);
#endif
                if (effect) {

                    FX_PlayEffect(effect, position, dir);
                }
            }
            return;
        }

        case 0xb5:
        case 0xb6:
        case 0xb7:
        {

            ByteToDir(es->eventParm, dir);

            ByteToDir(es->dmgFlags, reflect);

            CG_BulletHitEvent(es->otherEntityNum, position,
                              dir, reflect, CG_EventSurface(es->surfType), event);
            return;
        }

        case 0xb9:
        case 0xba:
        {

            CG_BulletHitClientEvent(es->otherEntityNum, position,
                                    CG_EventSurface(es->surfType), event);
            return;
        }

        case 0xbb:
        {

            ByteToDir(es->eventParm, dir);

            int surfType = CG_EventSurface(es->surfType);
            CG_PlaySoundAlias(0x3fe, position,
                              cgs->media.grenadeBounceSound[surfType]);

            {
#if COD2_RECONCILED
                EffectTemplate *effect = CG_EventImpactEffect(8, surfType);
#else
                char *fxLookup = (char *)cgs->media.fx;
                char *fxData = *(char **)(fxLookup + 4);
                EffectTemplate *effect = *(EffectTemplate **)(fxData + 0x2e0 + surfType * 4);
#endif
                if (effect) {

                    FX_PlayEffect(effect, position, dir);
                }
            }
            return;
        }

        case 0xbc:
        {

            ByteToDir(es->eventParm, dir);

            int surfType2 = CG_EventSurface(es->surfType);
            CG_PlaySoundAlias(0x3fe, position,
                              cgs->media.grenadeExplodeSound[surfType2]);

            {
#if COD2_RECONCILED
                EffectTemplate *effect = CG_EventImpactEffect(9, surfType2);
#else
                char *fxLookup = (char *)cgs->media.fx;
                char *fxData = *(char **)(fxLookup + 4);
                EffectTemplate *effect = *(EffectTemplate **)(fxData + 0x33c + surfType2 * 4);
#endif
                if (effect) {

                    FX_PlayEffect(effect, position, dir);
                }
            }

            weapon = es->weapon;
            {
                int wepOff = weaponDataOffset(weapon);
                char *wepDefs = CG_WeaponInfoBase();
#if COD2_RECONCILED
                EffectTemplate *effect = ((weaponInfo_t *)wepDefs)[weapon].projExplosionEffect;
#else
                EffectTemplate *effect = *(EffectTemplate **)(wepDefs + 0x164 + wepOff * 4);
#endif
                if (effect) {

                    FX_PlayEffect(effect, position, dir);
                }

                weapon = es->weapon;
                wepOff = weaponDataOffset(weapon);

#if COD2_RECONCILED
                snd_alias_list_t *sndAlias = ((weaponInfo_t *)wepDefs)[weapon].projExplosionSound;
#else
                int sndAlias = *(int *)(wepDefs + 0x168 + wepOff * 4);
#endif
                if (sndAlias != 0) {

                    CG_PlaySoundAlias(0x3fe, position, (snd_alias_list_t *)(sndAlias));
                }
            }
            return;
        }

        case 0xbd:
        {

            ByteToDir(es->eventParm, dir);

            weapon = es->weapon;
            {
                int wepOff = weaponDataOffset(weapon);
                char *wepDefs = CG_WeaponInfoBase();

                int surfType3 = CG_EventSurface(es->surfType);
                CG_PlaySoundAlias(0x3fe, position,
                                  cgs->media.rocketExplodeSound[surfType3]);

                {
#if COD2_RECONCILED
                    EffectTemplate *effect = CG_EventImpactEffect(10, CG_EventSurface(es->surfType));
#else
                    char *fxLookup = (char *)cgs->media.fx;
                    char *fxData = *(char **)(fxLookup + 4);
                    int surfType4 = es->surfType;
                    EffectTemplate *effect = *(EffectTemplate **)(fxData + 0x398 + surfType4 * 4);
#endif
                    if (effect) {

                        FX_PlayEffect(effect, position, dir);
                    }
                }

                weapon = es->weapon;
                wepOff = weaponDataOffset(weapon);
#if COD2_RECONCILED
                EffectTemplate *effect = ((weaponInfo_t *)wepDefs)[weapon].projExplosionEffect;
#else
                EffectTemplate *effect = *(EffectTemplate **)(wepDefs + 0x164 + wepOff * 4);
#endif
                if (effect) {

                    FX_PlayEffect(effect, position, dir);
                }

                weapon = es->weapon;
                wepOff = weaponDataOffset(weapon);
#if COD2_RECONCILED
                snd_alias_list_t *sndAlias = ((weaponInfo_t *)wepDefs)[weapon].projExplosionSound;
#else
                int sndAlias = *(int *)(wepDefs + 0x168 + wepOff * 4);
#endif
                if (sndAlias != 0) {

                    CG_PlaySoundAlias(0x3fe, position, (snd_alias_list_t *)(sndAlias));
                }
            }

            cg->nomarks = 0;
            return;
        }

        case 0xbe:
        {

            cg->nomarks = 1;

            ByteToDir(es->eventParm, dir);

            int surfType5 = CG_EventSurface(es->surfType);
            CG_PlaySoundAlias(0x3fe, position,
                              cgs->media.rocketExplodeSound[surfType5]);

            {
#if COD2_RECONCILED
                EffectTemplate *effect = CG_EventImpactEffect(10, CG_EventSurface(es->surfType));
#else
                char *fxLookup = (char *)cgs->media.fx;
                char *fxData = *(char **)(fxLookup + 4);
                int surfType6 = es->surfType;
                EffectTemplate *effect = *(EffectTemplate **)(fxData + 0x398 + surfType6 * 4);
#endif
                if (effect) {

                    FX_PlayEffect(effect, position, dir);
                }
            }

            weapon = es->weapon;
            {
                int wepOff = weaponDataOffset(weapon);
                char *wepDefs = CG_WeaponInfoBase();
#if COD2_RECONCILED
                EffectTemplate *effect = ((weaponInfo_t *)wepDefs)[weapon].projExplosionEffect;
#else
                EffectTemplate *effect = *(EffectTemplate **)(wepDefs + 0x164 + wepOff * 4);
#endif
                if (effect) {

                    FX_PlayEffect(effect, position, dir);
                }

                weapon = es->weapon;
                wepOff = weaponDataOffset(weapon);

#if COD2_RECONCILED
                snd_alias_list_t *sndAlias = ((weaponInfo_t *)wepDefs)[weapon].projExplosionSound;
#else
                int sndAlias = *(int *)(wepDefs + 0x168 + wepOff * 4);
#endif
                if (sndAlias != 0) {

                    CG_PlaySoundAlias(0x3fe, position, (snd_alias_list_t *)(sndAlias));
                }
            }

            cg->nomarks = 0;
            return;
        }

        case 0xbf:
        {

            ByteToDir(es->eventParm, dir);

            weapon = es->weapon;
            {
                int wepOff = weaponDataOffset(weapon);
                char *wepDefs = CG_WeaponInfoBase();
#if COD2_RECONCILED
                EffectTemplate *effect = ((weaponInfo_t *)wepDefs)[weapon].projExplosionEffect;
#else
                EffectTemplate *effect = *(EffectTemplate **)(wepDefs + 0x164 + wepOff * 4);
#endif
                if (effect) {

                    FX_WarpTime(es->time);

                    weapon = es->weapon;
                    wepOff = weaponDataOffset(weapon);
#if COD2_RECONCILED
                    effect = ((weaponInfo_t *)wepDefs)[weapon].projExplosionEffect;
#else
                    effect = *(EffectTemplate **)(wepDefs + 0x164 + wepOff * 4);
#endif
                    FX_PlayEffect(effect, position, dir);

                    FX_WarpTime(cg->time);
                }

                weapon = es->weapon;
                wepOff = weaponDataOffset(weapon);
#if COD2_RECONCILED
                snd_alias_list_t *sndAlias = ((weaponInfo_t *)wepDefs)[weapon].projExplosionSound;
#else
                int sndAlias = *(int *)(wepDefs + 0x168 + wepOff * 4);
#endif
                if (sndAlias == 0)
                    return;

                if (*(char *)((char *)es + 0x0a)  & 1) {
                    int cgTime2 = cg->time;
                    int esTime = es->time;
                    if (cgTime2 - esTime > 49)
                        return;
                }

                CG_PlaySoundAlias(0x3fe, position, (snd_alias_list_t *)(sndAlias));
            }
            return;
        }

        case 0xb3:
        {
            int csIndex = es->eventParm + 0x24e;
            const char *csStr = CL_GetConfigString(csIndex);
            CG_PlaySoundAliasByName(es->number, es->pos.trBase, csStr);
            return;
        }

        case 0xb4:
        {
            int csIndex = es->eventParm + 0x24e;
            const char *csStr = CL_GetConfigString(csIndex);
            CG_PlaySoundAliasAsMasterByName(es->number, es->pos.trBase, csStr);
            return;
        }

        case 0xc4:
        {
#if COD2_RECONCILED
            float radius = es->angles2[1];
#else
            int duration = es->angles2[1];
#endif
            int esTime = es->time;
            float intensity = es->angles2[0];
#if COD2_RECONCILED
            CG_StartShakeCamera(intensity, esTime, (const vec_t *)position, radius);
#else
            CG_StartShakeCamera(intensity, esTime, (const vec_t *)position, *(float *)&duration);
#endif
            return;
        }

        case 0xc6:
            CG_Obituary(cent);
            return;

        case 0xc2:
        {

            float *angles = (float *)es->apos.trBase;

            int fxIndex = cent->nextState.eventParm;
            int fxIdx = fxIndex - 1;
            if ((unsigned int)fxIdx > 62) {

                Com_Printf((const char *)"ERROR: CG_PlayFx called with invalid effect id %i\n", fxIndex);
                return;
            }

#if COD2_RECONCILED
            EffectTemplate *effect = cgs->fxs[fxIndex];
#else
            EffectTemplate *effect = *(EffectTemplate **)((char *)cgs + CGS_FX_DEATHFX + fxIdx * 4);
#endif

            AngleVectors(angles, forward, 0, up);

#if COD2_SYSTEM_SDK
            FX_PlayOrientedEffect(effect, position, forward, up);
#else
            FX_PlayEffect(effect, position, forward);
#endif
            return;
        }

        case 0xc3:
        {
            int csIndex2 = es->eventParm + 0x38e;
            const char *csStr2 = CL_GetConfigString(csIndex2);

            {
                signed char c0 = csStr2[0];
                signed char c1 = c0 ? csStr2[1] : 0;
#if COD2_RECONCILED
                int fxIdx2 = (c0 - '0') * 10 + c1 - '0';
                if ((unsigned int)(fxIdx2 - 1) > 62) {
                    CG_WrongServerNumber("effect", fxIdx2);
                    return;
                }
                EffectTemplate *effect = cgs->fxs[fxIdx2];
#else
                int fxIdx2 = c1 + c0 * 10;
                EffectTemplate *effect = *(EffectTemplate **)((char *)cgs + CGS_FX_CUSTOM + fxIdx2 * 4);
#endif
                FxBoltInfo boltInfo;
                scr_string_t tagName;

                boltInfo.dobjHandle = cent->nextState.number;
                tagName = SL_GetString(csStr2 + 2, 0);
                boltInfo.boneIndex = FX_GetBoneIndex(boltInfo.dobjHandle, tagName);

                Scr_SetString(&tagName, 0);

                if (boltInfo.boneIndex < 0)
                    return;

                FX_PlayEntityEffect(effect, position, 0, &boltInfo);
            }
            return;
        }

        default: {
            {
                static unsigned char unhandledSeen[256];
                unsigned int e = (unsigned int)event;
                if (e < 256 && !unhandledSeen[e]) {
                    unhandledSeen[e] = 1;
                    Com_DPrintf("CG_EntityEvent: unhandled event '%s' (%d) -- not yet reconstructed (warned once)\n",
                                CG_EventNames()[event], event);
                }
            }
            return;
        }

        }
    }
}

void CG_CheckEvents(centity_t *cent)
{
    char *c = (char *)cent;
    int eventSequence;
    int prevEventSeq;
    int i;
    int oldEventParm;
    int diff;

    if (((centity_t *)c)->nextState.eType > 10) {

        i = ((centity_t *)c)->previousEventSequence;
        if (i == 0) {

            ((centity_t *)c)->previousEventSequence = 1;

            CG_CalcEntityLerpPositions(cent);

            CG_EntityEvent(cent, ((centity_t *)c)->nextState.eType - 10);
        }
        return;
    }

    eventSequence = ((centity_t *)c)->nextState.eventSequence;
    if (eventSequence == 0) {

        ((centity_t *)c)->previousEventSequence = 0;
        return;
    }

    prevEventSeq = ((centity_t *)c)->previousEventSequence;

    if (eventSequence < prevEventSeq) {

        prevEventSeq -= 256;
        ((centity_t *)c)->previousEventSequence = prevEventSeq;
    }

    diff = eventSequence - prevEventSeq;
    if (diff > 4) {

        prevEventSeq = eventSequence - 4;
        ((centity_t *)c)->previousEventSequence = prevEventSeq;
    }

    if (((centity_t *)c)->previousEventSequence >= eventSequence) {

        ((centity_t *)c)->previousEventSequence = eventSequence;
        return;
    }

    CG_CalcEntityLerpPositions(cent);

    oldEventParm = (unsigned char)((centity_t *)c)->nextState.eventParm;
    i = ((centity_t *)c)->previousEventSequence;

    while (i != ((centity_t *)c)->nextState.eventSequence) {

        int ev = ((centity_t *)c)->nextState.events[i & 3];

        ((centity_t *)c)->nextState.eventParm =
            ((centity_t *)c)->nextState.eventParms[i & 3];

        CG_EntityEvent(cent, ev);

        i++;
    }

    ((centity_t *)c)->nextState.eventParm = (unsigned char)oldEventParm;

    ((centity_t *)c)->previousEventSequence =
        ((centity_t *)c)->nextState.eventSequence;
}
