#include "probe.h"
#include "mission.h"

extern int Scr_GetInt(unsigned);
static SpWorld *controlWorld;

static void AllowButton(scr_entref_t ref, unsigned button)
{
    if (ref.classnum || ref.entnum) Failure("player-control",ref.entnum);
    if (Scr_GetInt(0)) controlWorld->blockedButtons &= ~button;
    else controlWorld->blockedButtons |= button;
}
static void AllowProne(scr_entref_t ref) { AllowButton(ref,0x100); }
static void AllowCrouch(scr_entref_t ref) { AllowButton(ref,0x200); }
static void AllowJump(scr_entref_t ref) { AllowButton(ref,0x400); }

static void AllowStand(scr_entref_t ref) { AllowButton(ref,SP_BLOCK_STAND); }
static void AllowLeft(scr_entref_t ref) { AllowButton(ref,0x40); }
static void AllowRight(scr_entref_t ref) { AllowButton(ref,0x80); }
static void HealthShield(scr_entref_t ref)
{
    if (ref.classnum || ref.entnum) Failure("player-control",ref.entnum);
    controlWorld->healthShield = !!Scr_GetInt(0);
}
static void DontInterpolate(scr_entref_t ref)
{
    if (ref.classnum || ref.entnum) Failure("player-control",ref.entnum);
    controlWorld->blockedButtons |= SP_CAMERA_CUT;
}

BuiltinMethod CallsPlayerMethod(const char *name, SpWorld *scene)
{
    controlWorld = scene;
    if (!strcmp(name, "allowprone")) return (BuiltinMethod)AllowProne;
    if (!strcmp(name, "allowcrouch")) return (BuiltinMethod)AllowCrouch;
    if (!strcmp(name, "allowjump")) return (BuiltinMethod)AllowJump;
    if (!strcmp(name,"allowstand")) return (BuiltinMethod)AllowStand;
    if (!strcmp(name,"allowleanleft")) return (BuiltinMethod)AllowLeft;
    if (!strcmp(name,"allowleanright")) return (BuiltinMethod)AllowRight;
    if (!strcmp(name,"enablehealthshield")) return (BuiltinMethod)HealthShield;
    if (!strcmp(name,"dontinterpolate")) return (BuiltinMethod)DontInterpolate;
    return NULL;
}
