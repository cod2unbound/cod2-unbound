/* One authoritative player. The engine consumes a local command directly. */
#include "probe.h"
#include "player.h"
#include "collision.h"
#include "nav.h"
extern void Pmove(pmove_t *);
extern int PM_GetEffectiveStance(playerState_t *);
extern pmoveHandler_t pmoveHandlers[2];
extern int CM_PointContents(const float *, clipHandle_t);
extern void AddLeanToPosition(float *, float, float, float, float);
extern bgs_t *bgs;

const SpField spPlayerFields[] = {
    SP_FIELD(SpPlayer, ps.commandTime, "i32"), SP_FIELD(SpPlayer, ps.origin, "vec3"),
    SP_FIELD(SpPlayer, ps.velocity, "vec3"), SP_FIELD(SpPlayer, ps.oldVelocity, "vec2"),
    SP_FIELD(SpPlayer, ps.viewangles, "vec3"), SP_FIELD(SpPlayer, ps.delta_angles, "i32[3]"),
    SP_FIELD(SpPlayer, ps.pm_flags, "i32"), SP_FIELD(SpPlayer, ps.pm_time, "i32"),
    SP_FIELD(SpPlayer, ps.groundEntityNum, "i32"), SP_FIELD(SpPlayer, ps.viewHeightCurrent, "f32"),
    SP_FIELD(SpPlayer, ps.viewHeightTarget, "i32"), SP_FIELD(SpPlayer, ps.viewHeightLerpTime, "i32"),
    SP_FIELD(SpPlayer, ps.leanf, "f32"), SP_FIELD(SpPlayer, ps.mantleState, "mantle"),
    SP_FIELD(SpPlayer, previous, "usercmd"), SP_FIELD(SpPlayer, support, "slot+generation"),
    SP_FIELD(SpPlayer, input, "local-command"), SP_FIELD(SpPlayer, supportOrigin, "vec3"),
    SP_FIELD(SpPlayer, ps.pm_type, "i32"), SP_FIELD(SpPlayer, ps.bobCycle, "i32"),
    SP_FIELD(SpPlayer, ps.gravity, "i32"), SP_FIELD(SpPlayer, ps.speed, "i32"),
    SP_FIELD(SpPlayer, ps.mins, "vec3"), SP_FIELD(SpPlayer, ps.maxs, "vec3"),
    SP_FIELD(SpPlayer, ps.jumpTime, "i32"), SP_FIELD(SpPlayer, ps.jumpOriginZ, "f32"),
    SP_FIELD(SpPlayer, ps.vLadderVec, "vec3"), SP_FIELD(SpPlayer, ps.movementDir, "i32"),
    SP_FIELD(SpPlayer, ps.proneDirection, "f32"), SP_FIELD(SpPlayer, ps.proneDirectionPitch, "f32"),
    SP_FIELD(SpPlayer, ps.proneTorsoPitch, "f32"), SP_FIELD(SpPlayer, ps.viewHeightLerpTarget, "i32"),
    SP_FIELD(SpPlayer, ps.viewHeightLerpDown, "bool"), SP_FIELD(SpPlayer, ps.viewHeightLerpPosAdj, "f32"),
    SP_FIELD(SpPlayer, ps.weapon, "weapon-id"), SP_FIELD(SpPlayer, ps.offHandIndex, "weapon-id"),
    SP_FIELD(SpPlayer, ps.weaponstate, "i32"), SP_FIELD(SpPlayer, ps.weaponTime, "i32"),
    SP_FIELD(SpPlayer, ps.weaponDelay, "i32"), SP_FIELD(SpPlayer, ps.grenadeTimeLeft, "i32"),
    SP_FIELD(SpPlayer, ps.weapAnim, "i32"), SP_FIELD(SpPlayer, ps.fWeaponPosFrac, "f32"),
    SP_FIELD(SpPlayer, ps.aimSpreadScale, "f32"), SP_FIELD(SpPlayer, ps.weaponrechamber, "bits128"),
    SP_FIELD(SpPlayer, ps.weaponRestrictKickTime, "i32"), SP_FIELD(SpPlayer, ps.eventParms, "i32[4]"),
    SP_FIELD(SpPlayer, ps.eventSequence, "i32"), SP_FIELD(SpPlayer, ps.events, "i32[4]"), {0}
};
static SpWorld *active;
static bgs_t localState;
static void Trace(trace_t *hit, const float *from, const float *mins, const float *maxs,
                  const float *to, int skip, int mask)
{
    SpTrace(active, hit, from, to, mins, maxs, mask);
    /* Entity slots in a level need not fit the multiplayer wire format.
       Keep the actual support handle outside the engine player state. */
    hit->entityNum = hit->fraction < 1 || hit->startsolid ? 1022 : 1023;
}
static int Contents(const float *point, int skip, int mask)
{
    return CM_PointContents(point, 0) & mask;
}

/* The script runs after Pmove. Keep the resolved hull, support and
   view in sync without consuming a second command or firing triggers. */
static int PushPlayer(SpPlayer *p, const float *to)
{
    SpWorld *w = p->scene;
    SpHost *h = w->host;
    SpEntity *e = h->entities;
    playerState_t *ps = &p->ps;
    if (e->parent.generation || !h->state.grounded || ps->groundEntityNum == 1023 ||
        memcmp(e->pose.origin,ps->origin,sizeof(vec3_t))) return 0;
    trace_t hit = {0};
    SpTrace(w,&hit,ps->origin,to,ps->mins,ps->maxs,NAV_PLAYER_MASK);
    if (hit.startsolid || hit.allsolid || hit.fraction < 1) return 0;
    vec3_t down = {to[0],to[1],to[2]-1};
    SpId support = SpTrace(w,&hit,to,down,ps->mins,ps->maxs,NAV_PLAYER_MASK);
    if (hit.startsolid || hit.allsolid || hit.fraction >= 1 || hit.normal[2] < .7f) return 0;
    p->support = support;
    SpEntity *base = SpResolve(h,support);
    if (base) memcpy(p->supportOrigin,base->pose.origin,sizeof(vec3_t));
    memcpy(ps->origin,to,sizeof(vec3_t));
    memcpy(e->pose.origin,to,sizeof(vec3_t));
    memcpy(h->state.player.feet,to,sizeof(vec3_t));
    SpPlayerEye(p,h->state.eye);
    return 1;
}

void SpPlayerInit(SpPlayer *p, SpWorld *scene)
{
    memset(p, 0, sizeof(*p));
    memset(&localState, 0, sizeof(localState));
    p->scene = scene;
    scene->movement = p;
    scene->pushPlayer = PushPlayer;
    SpPose *spawn = &scene->host->entities[0].pose;
    playerState_t *ps = &p->ps;
    memcpy(ps->origin, spawn->origin, sizeof(ps->origin));
    memcpy(ps->viewangles, spawn->angles, sizeof(ps->viewangles));
    p->input.yaw = spawn->angles[1];
    p->input.pitch = spawn->angles[0];
    ps->speed = 190;
    ps->gravity = 800;
    ps->mins[0] = ps->mins[1] = -15;
    ps->maxs[0] = ps->maxs[1] = 15;
    ps->maxs[2] = 70;
    ps->viewHeightCurrent = ps->viewHeightTarget = 60;
    ps->groundEntityNum = 1023;
    ps->stats[0] = 100;
}

/* A dismount marker can start above the passenger. Preserve the
   horizontal motion, but stop the descending hull at a walkable floor.
   Update the link too, since the script may wait before detaching. */
static void LowerPassenger(SpPlayer *p, const SpEntity *parent, int mask)
{
    SpEntity *rider = p->scene->host->entities;
    float *to = rider->pose.origin;
    playerState_t *ps = &p->ps;
    if (to[2] >= ps->origin[2]) return;
    const char *kind = SpRead(p->scene->records+parent->pose.id.slot,"classname");
    if (!kind || strcmp(kind,"script_origin")) return;
    vec3_t from = {to[0],to[1],ps->origin[2]};
    trace_t hit;
    SpTrace(p->scene,&hit,from,to,ps->mins,ps->maxs,mask);
    if (hit.startsolid || hit.allsolid || hit.fraction >= 1 || hit.normal[2] < .7f) return;
    to[2] = from[2]+hit.fraction*(to[2]-from[2]);
    rider->relative[2] = to[2]-parent->pose.origin[2];
}

/* A mission can unlink the passenger at a seat tag below the truck's
   collision deck. Find the first clear standing space directly above
   those feet and trace back to the same vehicle. Leave scripted exits
   and obstructions belonging to the map alone. */
static void Dismount(SpPlayer *p, SpId seat, int mask)
{
    playerState_t *ps = &p->ps;
    vec3_t high;
    memcpy(high,ps->origin,sizeof(high));
    trace_t hit;
    for (int rise = 0; rise <= 72; rise += 4) {
        high[2] = ps->origin[2]+rise;
        SpId surface = SpTrace(p->scene,&hit,high,high,ps->mins,ps->maxs,mask);
        if (!hit.startsolid && !hit.allsolid) {
            if (!rise) return;
            surface = SpTrace(p->scene,&hit,high,ps->origin,ps->mins,ps->maxs,mask);
            if (surface.generation == seat.generation && !hit.startsolid &&
                hit.fraction < 1 && hit.normal[2] >= .7f)
                ps->origin[2] = high[2]-rise*hit.fraction;
            return;
        }
        if (surface.generation != seat.generation) return;
    }
}

int SpPlayerStep(SpPlayer *p)
{
    return SpPlayerCommand(p,0);
}

void SpPlayerFreeze(SpPlayer *p)
{
    p->input.forward = p->input.right = p->input.buttons = p->input.use = 0;
    /* Vehicle motion and setplayerangles can both turn a passenger
       after the last movement command. Freeze only the player's input. */
    const float *angles = p->scene->host->entities[0].pose.angles;
    p->input.yaw = angles[1];
    p->input.pitch = angles[0];
}

int SpPlayerCommand(SpPlayer *p, int passenger)
{
    SpHost *h = p->scene->host;
    SpPose *pose = &h->entities[0].pose;
    playerState_t *ps = &p->ps;
    unsigned blocked = p->scene->blockedButtons;
    SpId lastSupport = p->support;
    if (blocked & SP_CAMERA_CUT) {
        /* A cut can change the support and viewing transform even when
           the old and new world origins happen to coincide. */
        p->scene->blockedButtons &= ~SP_CAMERA_CUT;
        p->support = (SpId){0};
        ps->viewHeightLerpTime = 0;
        ps->viewHeightLerpPosAdj = ps->leanf = 0;
        ps->viewHeightCurrent = ps->viewHeightTarget;
        memset(ps->delta_angles, 0, sizeof(ps->delta_angles));
        p->input.pitch = pose->angles[0];
        p->input.yaw = pose->angles[1];
    }
    /* A script may teleport the player or turn the camera after Pmove. */
    if (memcmp(ps->origin, pose->origin, sizeof(ps->origin))) {
        memcpy(ps->origin, pose->origin, sizeof(ps->origin));
        memset(ps->velocity, 0, sizeof(ps->velocity));
        p->support = (SpId){0};
    }
    if (memcmp(ps->viewangles, pose->angles, sizeof(ps->viewangles))) {
        /* Passenger mouse input already starts at the rotated seat view. */
        if (!passenger) {
            p->input.pitch = pose->angles[0];
            p->input.yaw = pose->angles[1];
        }
        memset(ps->delta_angles, 0, sizeof(ps->delta_angles));
    }
    if (!SpAdvanceMovers(p->scene))
        return 0;
    SpEntity *seat = SpResolve(h, h->entities[0].parent);
    SpEntity *base = SpResolve(h, p->support);
    pmove_t pm = {0};
    pm.ps = ps;
    pm.tracemask = NAV_PLAYER_MASK;
    if (seat) {
        LowerPassenger(p,seat,pm.tracemask);
        memcpy(ps->origin, pose->origin, sizeof(ps->origin));
    } else if (base)
        for (int i = 0; i < 3; i++)
            ps->origin[i] += base->pose.origin[i] - p->supportOrigin[i];
    SpBody *support = SpBodyFor(p->scene,lastSupport);
    if (!seat && support && (support->contents & 0x00800000) && !support->brush)
        Dismount(p,lastSupport,pm.tracemask);
    /* The linked movement path keeps weapon and stance controls active.
       Normal movement treats a seat above the ground as free fall and
       drives the weapon spread to its maximum even at rest. */
    ps->pm_type = seat && passenger ? 1 : 0;
    pm.oldcmd = p->previous;
    pm.cmd.serverTime = ps->commandTime + SP_TICK_MS;
    pm.cmd.forwardmove = seat ? 0 : p->input.forward;
    pm.cmd.rightmove = seat ? 0 : p->input.right;
    pm.cmd.weapon = p->input.weapon;
    pm.cmd.offHandIndex = p->input.offhand;
    /* The vehicle owns translation. A passenger may still crouch,
       aim and use a personal weapon within the script's limits. */
    pm.cmd.buttons = p->input.buttons & ~blocked;
    if (seat) pm.cmd.buttons &= passenger ? ~0x400 : 0;
    if ((!seat || passenger) && (blocked & SP_BLOCK_STAND)) {
        pm.cmd.buttons &= ~0x400;
        if (!(pm.cmd.buttons & 0x300))
            pm.cmd.buttons |= !(blocked & 0x200) ? 0x200 : !(blocked & 0x100) ? 0x100 : 0;
    }
    pm.cmd.angles[0] = (int)(p->input.pitch * (65536.f / 360)) & 65535;
    pm.cmd.angles[1] = (int)(fmodf(p->input.yaw, 360) * (65536.f / 360)) & 65535;
    memcpy(pm.mins, ps->mins, sizeof(pm.mins));
    memcpy(pm.maxs, ps->maxs, sizeof(pm.maxs));
    pmoveHandler_t old = pmoveHandlers[0];
    bgs_t *previous = bgs;
    active = p->scene;
    pmoveHandlers[0] = (pmoveHandler_t){Trace, Contents, NULL};
    bgs = &localState;
    localState.time = pm.cmd.serverTime;
    Pmove(&pm);
    bgs = previous;
    pmoveHandlers[0] = old;
    active = NULL;
    p->previous = pm.cmd;
    p->support = (SpId){0};
    if (ps->groundEntityNum != 1023) {
        float end[3] = {ps->origin[0], ps->origin[1], ps->origin[2] - 1};
        trace_t hit;
        p->support = SpTrace(p->scene, &hit, ps->origin, end, pm.mins, pm.maxs, pm.tracemask);
        base = SpResolve(h, p->support);
        if (base)
            memcpy(p->supportOrigin, base->pose.origin, sizeof(p->supportOrigin));
    }
    if (seat) {
        memcpy(ps->origin, pose->origin, sizeof(ps->origin));
        memset(ps->velocity, 0, sizeof(ps->velocity));
        p->support = passenger ? seat->pose.id : (SpId){0};
        if (passenger)
            memcpy(p->supportOrigin,seat->pose.origin,sizeof(p->supportOrigin));
    }
    memcpy(pose->origin, ps->origin, sizeof(pose->origin));
    memcpy(pose->angles, ps->viewangles, sizeof(pose->angles));
    h->state.player.yaw = ps->viewangles[1] * (float)(M_PI / 180);
    p->scene->playerStance = PM_GetEffectiveStance(ps);
    SpPlayerEye(p, h->state.eye);
    memcpy(h->state.viewAngles, ps->viewangles, sizeof(h->state.viewAngles));
    memcpy(h->state.velocity, ps->velocity, sizeof(h->state.velocity));
    int grounded = ps->groundEntityNum != 1023;
    if (!grounded && h->state.grounded && ps->velocity[2] > 0 && !SpEmit(h, pose->id, "jump"))
        return 0;
    if (grounded && !h->state.grounded && h->state.tick > 1 && !SpEmit(h, pose->id, "land"))
        return 0;
    if (p->input.use && !p->scene->using && !SpEmit(h, pose->id, "use"))
        return 0;
    h->state.grounded = grounded;
    p->scene->look = SpLookAtBrush;
    p->scene->useScore = SpUseScore;
    return SpCheckTriggers(p->scene, p->input.use, SpContactBrush);
}

int SpPlayerProne(const SpPlayer *p)
{
    /* PM_GetEffectiveStance returns 1 for the prone view height and
       2 for crouch, including a crouch forced by a low ceiling. */
    return p->scene->playerStance == 1;
}

void SpPlayerEye(const SpPlayer *p, float *eye)
{
    memcpy(eye, p->ps.origin, sizeof(vec3_t));
    eye[2] += p->ps.viewHeightCurrent;
    AddLeanToPosition(eye, p->ps.viewangles[1], p->ps.leanf, 16, 16);
}
