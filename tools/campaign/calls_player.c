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
extern void Scr_AddInt(int);
static void Contents(scr_entref_t ref)
{
    SpHost *h = controlWorld->host;
    if (ref.classnum || ref.entnum >= h->count) Failure("contents-entity",ref.entnum);
    SpBody *b = SpBodyFor(controlWorld,h->entities[ref.entnum].pose.id);
    if (!b) Failure("contents-lifetime",ref.entnum);
    int previous = b->contents;
    b->contents = Scr_GetInt(0);
    b->solid = b->contents != 0;
    Scr_AddInt(previous);
}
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
    if (!strcmp(name,"setcontents")) return (BuiltinMethod)Contents;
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

#include "controls.h"
#include <stdio.h>
#include <strings.h>
#include <string.h>

/* The window and the VM share labels. Headless workers retain defaults. */
static char controlNames[SP_KEY_CONTROLS][64];
void SpControlLabel(SpControl control, const char *name)
{
    if ((unsigned)control < SP_KEY_CONTROLS)
        snprintf(controlNames[control],sizeof(controlNames[control]),"%s",name ? name : "");
}

static const char *const defaults[] = {
    "W","S","A","D","SPACE","C","Z","V","F","MOUSE1","MOUSE2","R","G","Q","B","L","E","TAB","1","2",
    [SP_KEY_CONTROLS] = "MWHEELDOWN","MWHEELUP","KEY_UNBOUND"
};

static const char *PhysicalKey(SpControl control)
{
    return control < SP_KEY_CONTROLS && *controlNames[control] ? controlNames[control] : defaults[control];
}

unsigned char SpScriptKey(const char *label)
{
    for (unsigned i = 0; i < sizeof(defaults)/sizeof(*defaults); ++i)
        if (!strcmp(defaults[i],label)) return i+1;
    return 0;
}

const char *SpHintText(char *out, size_t size, const char *text, const unsigned char keys[4])
{
    /* A use trigger normally supplies only a string reference. Its first
       placeholder is the Use button. Printed messages pass explicit keys. */
    static const unsigned char use[] = {SP_KEY_USE+1,0,0,0};
    if (!keys) keys = use;
    if (!size || !strstr(text,"&&")) return text;
    size_t written = 0;
    for (const char *p = text; *p; ) {
        unsigned key = p[0] == '&' && p[1] == '&' && p[2] >= '1' && p[2] <= '4' ? keys[p[2]-'1'] : 0;
        int replace = key && key <= sizeof(defaults)/sizeof(*defaults);
        const char *part = replace ? PhysicalKey(key-1) : p;
        size_t length = replace ? strlen(part) : 1;
        if (length >= size-written) return text;
        memcpy(out+written,part,length);
        written += length;
        p += replace ? 3 : 1;
    }
    out[written] = 0;
    return out;
}

static const char *Binding(const char *action, int physical)
{
    static const struct { const char *name; SpControl control; } bindings[] = {
        {"+moveup",SP_KEY_JUMP}, {"+gostand",SP_KEY_JUMP}, {"+prone",SP_KEY_PRONE}, {"+movedown",SP_KEY_CROUCH},
        {"+melee",SP_KEY_MELEE}, {"+attack",SP_KEY_ATTACK}, {"+speed_throw",SP_KEY_AIM}, {"+reload",SP_KEY_RELOAD},
        {"+activate",SP_KEY_USE}, {"+use",SP_KEY_USE}, {"+frag",SP_KEY_FRAG}, {"+smoke",SP_KEY_SMOKE},
        {"+speed",SP_KEY_AIM}, {"+forward",SP_KEY_FORWARD}, {"+back",SP_KEY_BACK},
        {"+moveleft",SP_KEY_LEFT}, {"+moveright",SP_KEY_RIGHT}, {"+leanleft",SP_KEY_LEAN_LEFT},
        {"+leanright",SP_KEY_LEAN_RIGHT}, {"+scores",SP_KEY_OBJECTIVES}, {"+smokegrenade",SP_KEY_SMOKE},
        {"+fraggrenade",SP_KEY_FRAG}, {"gocrouch",SP_KEY_CROUCH}, {"goprone",SP_KEY_PRONE},
        {"+binoculars",SP_KEY_BINOCULARS}, {"weaponslot primary",SP_KEY_PRIMARY}, {"weaponslot primaryb",SP_KEY_SECONDARY}
    };
    if (!strcasecmp(action,"weapnext")) return "MWHEELDOWN";
    if (!strcasecmp(action,"weapprev")) return "MWHEELUP";
    for (unsigned i = 0; i < sizeof(bindings)/sizeof(*bindings); ++i) {
        if (strcasecmp(action,bindings[i].name)) continue;
        SpControl c = bindings[i].control;
        return physical ? PhysicalKey(c) : defaults[c];
    }
    return NULL;
}

const char *SpBinding(const char *action)
{
    return Binding(action,1);
}

extern scrVmPub_t scrVmPub;
extern const char *Scr_GetString(unsigned);
extern unsigned SL_GetString_(const char *, unsigned, int);
extern void Scr_MakeArray(void), Scr_AddString(const char *), Scr_AddArray(void);
extern void Scr_AddArrayStringIndexed(unsigned), SL_RemoveRefToString(unsigned);

static void KeyField(const char *name, const char *label)
{
    unsigned key = SL_GetString_(name,0,0xf);
    Scr_AddString(label ? label : "KEY_UNBOUND");
    /* scr_vm represents localized strings with the same string table
       reference, distinguished by the type used for comparison. */
    scrVmPub.top->type = 3;
    Scr_AddArrayStringIndexed(key);
    SL_RemoveRefToString(key);
}

void CallsBinding(void)
{
    /* Interning a physical key here would change suspended locals and
       the VM string table when replaying after a control change. */
    const char *label = Binding(Scr_GetString(0),0);
    Scr_MakeArray();
    if (label) {
        Scr_AddString(label);
        Scr_AddArray();
    }
    KeyField("key1",label);
    KeyField("key2",NULL);
    unsigned count = SL_GetString_("count",0,0xf);
    Scr_AddInt(label != NULL);
    Scr_AddArrayStringIndexed(count);
    SL_RemoveRefToString(count);
}
