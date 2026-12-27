/* A player presses the use key at a machine gun; what the gun and the player are then.
 * misc_use.c has the arithmetic of the single functions; this is the way from the key to the gun and back. */
#include "common_types.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

extern void Player_UpdateActivate(gentity_t *ent);
extern void turret_use(gentity_t *self, gentity_t *owner, gentity_t *activator);
extern void turret_think_client(gentity_t *self);
extern void G_InitTurrets(void);
extern void G_SpawnTurret(gentity_t *self, const char *weapon);

enum { USE = 0x20, NOBODY = 1023, WORLD = 1022, STAND = 140, CROUCH = 141, PRONE = 142, GUN_HANDLER = 14 };

level_locals_t level;
gentity_t g_entities[1024];
void *imp_g_entities = g_entities;
turretInfo_s turretInfo[32];
entityHandler_t entityHandlers[20];
static gclient_t clients[4];
static dvar_t zero;
const dvar_t *g_useholdspawndelay = &zero, *g_useholdtime = &zero;
static WeaponDef weapon;
static gentity_t *const gun = &g_entities[70];
static int events[8], eventCount;

WeaponDef *BG_GetWeaponDef(int index) { assert(index == 5); return &weapon; }
int G_GetWeaponIndexForName(const char *name) { assert(!strcmp(name, "mg42_bipod_stand_mp")); return 5; }
int Scr_IsSystemActive(int system) { (void)system; return 1; }
void Scr_AddEntity(gentity_t *ent) { (void)ent; }
void Scr_Notify(gentity_t *ent, unsigned short name, unsigned int count) { (void)ent; (void)name; (void)count; }
void SV_LinkEntity(gentity_t *ent) { ent->r.linked = 1; }
void SV_UnlinkEntity(gentity_t *ent) { ent->r.linked = 0; }
void SetClientViewAngle(gentity_t *ent, const vec_t *angles) { memcpy(ent->client->ps.viewangles, angles, sizeof(vec3_t)); }
void BG_PlayerStateToEntityState(playerState_t *ps, entityState_t *s, int snap, byte handler) { (void)ps; (void)s; (void)snap; (void)handler; }
void G_DObjUpdate(gentity_t *ent) { (void)ent; }
void G_SetOrigin(gentity_t *ent, const vec_t *origin) { memmove(ent->r.currentOrigin, origin, sizeof(vec3_t)); }
void G_SetAngle(gentity_t *ent, const vec_t *angles) { memmove(ent->r.currentAngles, angles, sizeof(vec3_t)); }
void G_AddEvent(gentity_t *ent, int event, unsigned int parm)
{
    assert(ent->client && !parm && eventCount < 8);
    events[eventCount++] = event;
}

static void Setup(void)
{
    memset(&level, 0, sizeof(level));
    memset(g_entities, 0, sizeof(g_entities));
    memset(clients, 0, sizeof(clients));
    level.time = 5000;
    level.initializing = 1;
    level.gentities = g_entities;
    level.clients = clients;
    weapon.weapClass = WEAPCLASS_TURRET;
    weapon.leftArc = weapon.rightArc = 45;
    weapon.topArc = weapon.bottomArc = 30;
    weapon.szFireLoopSound = weapon.szFireLoopSoundPlayer = weapon.szFireStopSound = weapon.szFireStopSoundPlayer = "";
    entityHandlers[GUN_HANDLER].use = (fn_use)turret_use;
    for (int i = 0; i < 1024; ++i)
        g_entities[i].s.number = i;
    G_InitTurrets();
    G_SpawnTurret(gun, "mg42_bipod_stand_mp");
    assert(gun->pTurretInfo && gun->s.eType == 9 && gun->r.linked);
    gun->handler = GUN_HANDLER; /* turret_think_init, a frame after the spawn */
    gun->r.ownerNum = NOBODY;
    for (int i = 0; i < 4; ++i) {
        gentity_t *ent = &g_entities[i];
        ent->client = &clients[i];
        clients[i].ps.clientNum = i;
        clients[i].ps.groundEntityNum = WORLD;
        clients[i].ps.viewlocked_entNum = clients[i].useHoldEntity = NOBODY;
        clients[i].ps.cursorHintEntIndex = 70; /* the gun is under the cursor */
        clients[i].sess.sessionState = SESS_STATE_PLAYING;
        ent->r.currentOrigin[0] = -40; /* behind it */
        ent->r.currentOrigin[1] = i;
        ent->r.linked = 1;
    }
    eventCount = 0;
}

/* One movement command, as ClientThink_real hands it on. */
static void Command(int player, int buttons)
{
    gclient_t *client = &clients[player];
    client->oldbuttons = client->buttons;
    client->buttons = buttons;
    client->latched_buttons = ~client->oldbuttons & client->buttons;
    Player_UpdateActivate(&g_entities[player]);
}

static void Press(int player) { Command(player, 0); Command(player, USE); Command(player, 0); }

/* The end of a server frame, as ClientEndFrame ends it for a player on a gun. */
static void EndFrame(void)
{
    level.time += 50;
    for (int i = 0; i < 4; ++i)
        if (clients[i].ps.eFlags & 0x300)
            turret_think_client(&g_entities[clients[i].ps.viewlocked_entNum]);
}

static int On(int player)
{
    gentity_t *ent = &g_entities[player];
    int on = (clients[player].ps.eFlags & 0x300) != 0;
    if (on) {
        assert(ent->active == 1 && gun->active == 1 && gun->r.ownerNum == player);
        assert(clients[player].ps.viewlocked && clients[player].ps.viewlocked_entNum == 70);
    } else {
        assert(!ent->active && gun->r.ownerNum != player);
        assert(!clients[player].ps.viewlocked && clients[player].ps.viewlocked_entNum == NOBODY);
    }
    return on;
}

static void Off(int player, int stance)
{
    assert(!On(player) && !gun->active && gun->r.ownerNum == NOBODY);
    assert(eventCount == 1 && events[0] == stance);
    eventCount = 0;
}

static void Stances(void)
{
    static const struct { int flags, event; } stance[] = {{0, STAND}, {2, CROUCH}, {1, PRONE}};
    for (int i = 0; i < 3; ++i) {
        for (int gunStance = 0; gunStance < 3; ++gunStance) {
            Setup();
            gun->pTurretInfo->stance = gunStance;
            clients[0].ps.pm_flags = stance[i].flags;
            Press(0);
            EndFrame();
            assert(On(0) && !eventCount);
            /* Away from where they stood while on the gun: back to that place when off. */
            g_entities[0].r.currentOrigin[0] = 7;
            Press(0);
            EndFrame();
            Off(0, stance[i].event);
            assert(g_entities[0].r.currentOrigin[0] == -40 && g_entities[0].r.currentOrigin[1] == 0);
            Press(0);
            EndFrame();
            assert(On(0)); /* and on again */
        }
    }
}

static void Taken(void)
{
    Setup();
    Press(0);
    Press(1); /* in the same frame, a moment later */
    EndFrame();
    assert(On(0) && !On(1) && !eventCount);
    Press(1);
    EndFrame();
    assert(On(0) && !On(1) && !eventCount);
    Press(0);
    EndFrame();
    Off(0, STAND);
    Press(1);
    EndFrame();
    assert(!On(0) && On(1));
}

static void TwoPresses(void)
{
    Setup();
    Press(0);
    Press(0); /* both in one frame: on, and off at its end */
    assert(g_entities[0].active == 2);
    EndFrame();
    Off(0, STAND);
    Press(1);
    EndFrame();
    assert(On(1)); /* nothing of the first player's stays on the gun */
    Command(1, USE);
    EndFrame();
    Off(1, STAND);
    Command(1, USE); /* the key is still down: one press, not one for each frame */
    EndFrame();
    assert(!On(1));
}

static void AfterAFall(void)
{
    Setup();
    clients[0].ps.groundEntityNum = NOBODY;
    Press(0);
    EndFrame();
    assert(!On(0) && !gun->active);
    clients[0].ps.groundEntityNum = WORLD;
    EndFrame();
    assert(!On(0)); /* the press in the air is over */
    Press(0);
    EndFrame();
    assert(On(0));
}

static void Death(void)
{
    Setup();
    clients[0].ps.pm_flags = 2;
    Press(0);
    EndFrame();
    assert(On(0));
    clients[0].sess.sessionState = SESS_STATE_DEAD;
    EndFrame();
    Off(0, CROUCH);
    Press(1);
    EndFrame();
    assert(On(1) && !On(0));
}

static void Restart(void)
{
    for (int round = 0; round < 3; ++round) {
        Setup(); /* clears the guns, as a new map or a restart does, with a player on one of them */
        for (int i = 1; i < 32; ++i)
            G_SpawnTurret(&g_entities[100 + i], "mg42_bipod_stand_mp");
        for (int i = 1; i < 32; ++i)
            for (int j = 0; j < i; ++j)
                assert(g_entities[100 + i].pTurretInfo != (j ? g_entities[100 + j].pTurretInfo : gun->pTurretInfo));
        Press(round);
        EndFrame();
        assert(On(round) && !eventCount);
    }
}

int main(int argc, char **argv)
{
    static const struct { const char *name; void (*run)(void); } cases[] = {
        {"stances", Stances}, {"taken", Taken}, {"two-presses", TwoPresses},
        {"after-a-fall", AfterAFall}, {"death", Death}, {"restart", Restart}};
    assert(argc == 2);
    for (unsigned int i = 0; i < sizeof(cases) / sizeof(*cases); ++i)
        if (!strcmp(argv[1], cases[i].name)) {
            cases[i].run();
            return 0;
        }
    abort();
}
