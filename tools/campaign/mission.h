#ifndef CAMPAIGN_MISSION_H
#define CAMPAIGN_MISSION_H
#include "host.h"
void MissionInit(const char *map);
void MissionLocation(const char *);
void MissionRead(unsigned bytes);
void MissionTag(const char *, const char *, const float (*)[3]);
void MissionField(const char *, const char *);
void MissionBind(void);
void MissionPaths(scr_entref_t, int);
typedef struct { char name[128]; int frames, rate, loop; float start[4], finish[4]; } SpClip;
const SpClip *MissionNode(unsigned arg);
const SpClip *MissionClip(unsigned arg);
void MissionLoadRoles(void);
int MissionAnimating(SpId);
int MissionInVolume(SpId, const float *);
void MissionDressSpawn(unsigned, SpId, const char *);
void MissionRange(const char *,float,float);
void MissionShotAlias(const char *,const char *);
void MissionSound(scr_entref_t,const char *,const char *);
void MissionProjectile(const char *, const char *);
void MissionGun(const char *, const char *);
#include "live.h"
void MissionPresentation(SpPresentation *, SpHost *);
void MissionHudField(int, int, int);
void MissionFades(void);
void CallsShakeStart(SpPresentation *, SpHost *);
void CallsEarthquake(void);
int CallsRumbleData(const char *);
void CallsRumbleStart(SpPresentation *, SpHost *);
void CallsRumble(scr_entref_t);
void CallsLoopRumble(scr_entref_t);
void CallsStopRumble(scr_entref_t);
void CallsRumbleAt(void);
float CallsRumbleLevel(const SpPresentation *, unsigned, const float *);
void CallsObjectivesStart(SpPresentation *);
void CallsCurrent(void);
void CallsAdditional(void);
void CallsMarker(void);
BuiltinFunction MissionDisplayFunction(const char *);
BuiltinMethod MissionDisplayMethod(const char *);
void MissionWeapon(const char *, int, int, int, int);
void MissionWeapons(SpInventory *);
BuiltinMethod MissionWeaponMethod(const char *);
SpMission *MissionPrepare(void);
void MissionRun(scr_func_t entry);
int MissionTick(SpHost *);
int MissionPending(void);
int MissionWaiting(void);
void MissionStats(void);
BuiltinFunction MissionFunction(const char *);
BuiltinMethod MissionMethod(const char *);
BuiltinMethod CallsPlayerMethod(const char *, SpWorld *);
_Noreturn void Failure(const char *, unsigned);
_Noreturn void Stop(const char *);
#endif
