/* Policy for the check window. Deliberately independent of the VM,
   the actor list, combat results and the player's numerical health. */
#ifdef CAMPAIGN_WINDOW
#include "probe.h"
#endif
#include "drive.h"
#include <math.h>
#include <string.h>
#include <strings.h>

void SpDriveFacing(SpObservation *o, const float *view)
{
    /* Pmove can limit a prone turn and keep the offset after standing.
       Move the mouse from the resulting view. A mounted gun slews
       toward a separate command, so keep its requested direction. */
    if (o->mounted) {
        o->pitch = remainderf(o->pitch,360);
        return;
    }
    o->pitch = remainderf(view[0],360);
    o->yaw = remainderf(view[1],360);
}

/* A player can keep running instead of stopping to aim in an exposed
   doorway. Only a timed movement leg can take priority over a warning.
   A preceding compass deadline still expires while aiming. */
int SpDriveMove(SpLeg *legs, unsigned count, unsigned *index,
                const SpObservation *o, SpControls *out)
{
    unsigned i = *index;
    if (i >= count || o->reply || o->mounted) return 0;
    if (!legs[i].radius && legs[i].ticks && o->tick >= legs[i].ticks) ++i;
    if (i >= count) return 0;
    SpLeg *leg = legs+i;
    if (!leg->ticks || leg->radius <= 0 || leg->point[2] != -1) return 0;
    *out = (SpControls){o->pitch,leg->point[0],""};
    strcpy(out->keys,leg->keys);
    *index = i + (--leg->ticks == 0);
    return 1;
}

/* Alternating forward and reverse headings can move on every tick
   without getting anywhere. Count only uninterrupted automatic walks. */
int SpDriveLoop(SpWalkProgress *walk, const float *p, int walking)
{
    if (!walking) {
        walk->steps = 0;
        return 0;
    }
    if (!walk->steps) memcpy(walk->start,p,sizeof(walk->start));
    if (walk->steps++ < 64) return 0;
    float dx = p[0]-walk->start[0], dy = p[1]-walk->start[1], dz = p[2]-walk->start[2];
    memcpy(walk->start,p,sizeof(walk->start));
    walk->steps = 1;
    return dx*dx+dy*dy+dz*dz < 128*128;
}

/* Both compass projections start at the player's feet. Comparing their
   endpoints in world space would also count the distance walked. */
int SpDriveTurn(const float *planned, const float *p, const float *to)
{
    float dx = to[0]-p[0]-planned[0], dy = to[1]-p[1]-planned[1];
    return dx*dx+dy*dy > 256*256;
}

/* Near a tight turn, a full-speed sidelong approach can keep circling
   the mark. Release forward until slow enough to turn toward it. */
int SpDriveCoast(const float *previous, const float *p, const float *to)
{
    float dx = p[0]-previous[0], dy = p[1]-previous[1];
    float x = to[0]-p[0], y = to[1]-p[1];
    float distance2 = x*x+y*y, speed2 = dx*dx+dy*dy, dot = dx*x+dy*y;
    return distance2 < 64*64 && speed2 > 3*3 && (dot < 0 || 4*dot*dot < speed2*distance2);
}

/* The eight keyboard directions let us keep an exact walking bearing
   and look within half a sector of the requested view. Positive yaw
   looks left, so the matching step is to the right. */
void SpDriveWalk(const SpLeg *leg, float bearing, int coast, SpControls *out)
{
    static const char *const steps[] = {"w","wd","d","sd","s","sa","a","wa"};
    int turn = leg->facing ? (int)lroundf(remainderf(leg->yaw-bearing,360)/45) : 0;
    *out = (SpControls){leg->facing ? leg->pitch : 0,bearing+45*turn,""};
    if (!coast) strcpy(out->keys,steps[(turn+8)%8]);
    if (strcmp(leg->keys,".")) strcat(out->keys,leg->keys);
}

/* The route chooses the view, but the graph chooses the stance. A
   ladder, vault or detour still needs the ordinary forward approach. */
void SpDrivePathView(const SpLeg *leg, unsigned stuck, SpControls *out)
{
    if (!leg->facing || stuck >= 8 || out->pitch || strchr(out->keys,'x')) return;
    SpLeg walk = *leg;
    const char *stance = strpbrk(out->keys,"cz");
    walk.keys[0] = stance ? *stance : '.';
    walk.keys[1] = 0;
    SpDriveWalk(&walk,out->yaw,0,out);
}

/* A path mark above open ground need not be at the player's feet.
   Keep the ordinary height test on authored climbs and vaults. */
int SpDriveAtNode(const Nav *g, const float *p, const float *q, float r, const NavLink *edge)
{
    if (hypot(q[0]-p[0],q[1]-p[1]) > r) return 0;
    if (fabsf(p[2]-q[2]) < 72) return 1;
    if (q[2] < p[2] || q[2]-p[2] > 240 || (edge && (edge->ladder || edge->wallHop))) return 0;
    return !g->trace(g->context,p,q,NAV_PLAYER|NAV_STAND);
}

/* A second selection while the old weapon is lowering cancels the
   switch. Keep walking if both carried weapons are empty. */
int SpDriveSwap(const SpInventory *inv)
{
    if (!inv->current || inv->current != inv->selected) return 0;
    int slot = inv->current == inv->slots[0] ? 1 : 0;
    int id = inv->slots[slot];
    if (!id || id == inv->current || !inv->items[id].owned ||
        (!inv->items[id].clip && !inv->items[id].reserve)) return 0;
    return slot+1;
}

int SpDriveScan(const SpObservation *o, const SpLeg *leg)
{
    /* A gunner can hold the sight on a fixed position while the
       vehicle moves. An automatic turn toward a passing soldier
       would also prevent the timed aim from ever starting. */
    if (o->mounted && leg && leg->ticks && leg->radius < 0) return 0;
    return o->armed && !o->reply;
}

int SpDriveArmor(const char *model)
{
    return model && (!strcasecmp(model,"xmodel/vehicle_panzer_ii") ||
                     !strcasecmp(model,"xmodel/german_artillery_flak88"));
}

int SpDriveSurrender(const char *motion)
{
    for (const char *p = motion; p && *p; ++p)
        if (!strncasecmp(p,"surrender",9)) return 1;
    return 0;
}

/* Project the visible hull onto the horizontal sight line. A 64-unit
   half-width can present a 91-unit diagonal. Allow for the muzzle
   below the eye and the next step of a moving column. */
int SpDriveScreened(const float *eye, const float *to, const float *hull)
{
    float x = to[0]-eye[0], y = to[1]-eye[1], length2 = x*x+y*y;
    if (!length2) return 0;
    float dx = hull[0]-eye[0], dy = hull[1]-eye[1];
    float t = (dx*x+dy*y)/length2;
    if (t <= 0 || t >= 1) return 0;
    float height = eye[2]+t*(to[2]-eye[2])-hull[2];
    dx -= t*x;
    dy -= t*y;
    return height >= -16 && height <= 104 && dx*dx+dy*dy <= 112*112;
}

float SpDriveAngle(float y, float x)
{
    /* Match vehicle bearings: round the double-precision angle once
       before converting radians to degrees. */
    return (float)atan2(y,x)*(180/M_PI);
}

int SpDriveMarker(unsigned markers, unsigned turn)
{
    if (!markers) return -1;
    unsigned count = 0;
    for (unsigned bits = markers; bits; bits &= bits-1) ++count;
    turn %= count;
    for (int k = 0; k < 32; ++k)
        if ((markers & (1u<<k)) && !turn--) return k;
    return -1;
}

float SpDriveRange(const float *fog, float cull)
{
    float range = cull > 0 ? fminf(cull,8192) : 8192;
    /* In exponential fog the end field is a placeholder. Use the same
       minimum transmission as the campaign smoke visibility check. */
    if (fog[2] > 0 && fog[2] < 1) return fminf(range,-(float)log(.2f)/fog[2]);
    return fog[1] > fog[0] ? fminf(range,fog[1]) : range;
}

/* Try the centre of each posture first. Under fire, look along the
   shoulders too. A leaning soldier or a low wall can hide the entire
   centre line. These points are candidates only, never hit evidence. */
int SpDriveSample(const float *origin, const float *left, unsigned index, int warning,
                  unsigned sight, float *point)
{
    /* Try the requested height through the same visibility and weapon
       traces, then use the usual samples if the pose or cover hides it. */
    if (sight) {
        if (!index) {
            memcpy(point,origin,3*sizeof(float));
            point[2] += sight;
            return 1;
        }
        --index;
    }
    static const float heights[] = {61,46,36,22,13,0,-13,-26,-39,-52};
    unsigned n = sizeof(heights)/sizeof(*heights);
    if (index >= n + (warning ? 10 : 0)) return 0;
    float offset = index < n ? 0 : (index-n)%2 ? 8 : -8;
    for (int j = 0; j < 3; ++j) point[j] = origin[j]+offset*left[j];
    point[2] += heights[index < n ? index : (index-n)/2];
    return 1;
}

int SpInFrame(const float *eye, const float *axis, const float *point, float x, float y, float lens)
{
    float local[3] = {0};
    for (int i = 0; i < 3; ++i)
        for (int j = 0; j < 3; ++j)
            local[i] += axis[3*i+j]*(point[j]-eye[j]);
    float halfHeight = local[0]*(float)tan(y*(M_PI/360));
    return local[0] > 4 && fabsf(local[1]) < local[0]*(float)tan(x*(M_PI/360)) &&
           fabsf(local[2]) < halfHeight && (!lens || (float)hypot(local[1],local[2]) < halfHeight*lens);
}

/* A visible figure may be behind a gun shield or a gap too narrow to
   fire through. Break a long burst and change position, using only
   the time spent shooting and the player's on-screen warning. */
int SpReposition(SpTactics *t, const SpObservation *o)
{
    if (o->warning || o->tick < t->cover || o->use) {
        t->advance = 0;
        return 0;
    }
    if (t->fire >= 32) t->advance = o->tick+16;
    return o->tick < t->advance;
}

/* Turning the sight does not steer the hull. Match the walking probe's
   recovery manoeuvre with keyboard controls, alternating the side on
   each attempt. The driver owns this state, never the mission. */
void SpDriveTank(SpDetour *d, unsigned now, unsigned stuck, float heading, SpControls *out)
{
    /* A corner of the hull can catch on a slope during a pivot.
       Count only turns that survived aiming and actually went to input. */
    d->stalled = d->turning && !d->began && heading == d->heading ? d->stalled+1 : 0;
    d->heading = heading;
    if (!d->began && (stuck >= 14 || d->stalled >= 14)) {
        d->began = now;
        ++d->attempts;
    }
    if (d->began) {
        unsigned age = now-d->began;
        if (age < 88) {
            strcpy(out->keys,age < 22 ? "s" : age >= 46 ? "w" : d->attempts & 1 ? "d" : "a");
            return;
        }
        d->began = 0;
    }
    float turn = remainderf(out->yaw-heading,360);
    strcpy(out->keys,fabsf(turn) > 40 ? "" : "w");
    if (fabsf(turn) > 5) strcat(out->keys,turn < 0 ? "d" : "a");
}

/* Cover can block a bullet without obscuring the uniform. Use only
   the visible direction and the change in the ammunition display. */
static void Reposition(SpTactics *t, const SpObservation *o, SpControls *out)
{
    if (!t->clip || o->clip > t->clip || o->tick-t->lastSeen > 40 ||
        fabsf(remainderf(o->aimYaw-t->bearing,360)) > 2 || fabsf(o->aimPitch-t->elevation) > 2) {
        t->rounds = 0;
        t->bearing = o->aimYaw;
        t->elevation = o->aimPitch;
    } else if (o->clip < t->clip && ++t->rounds >= 3) {
        t->rounds = 0;
        t->sidestep = o->tick+10;
        ++t->attempts;
    }
    t->clip = o->clip;
    if (o->tick < t->sidestep) strcat(out->keys,t->attempts & 1 ? "d" : "a");
}

/* The sight is above the barrel. If a target stays in the same part
   of the sight while stopped, try the upper hull before driving on. */
static void EngageArmor(SpTactics *t, const SpObservation *o, SpControls *out)
{
    if (!t->armorRange || o->tick-t->lastSeen > 4 ||
        fabsf(o->armorRange-t->armorRange) > 128 ||
        fabsf(remainderf(o->aimYaw-t->armorYaw,360)) > 5) {
        t->armorYaw = o->aimYaw;
        t->armorRange = o->armorRange;
        t->armorSince = o->tick;
    }
    unsigned age = o->tick-t->armorSince;
    if (o->armorRange < 480) strcpy(out->keys,"s");
    else if (age < 192) {
        out->keys[0] = 0;
        float rise = age < 64 ? 0 : age < 128 ? 28 : 48;
        out->pitch -= (float)atan2(rise,o->armorRange)*(float)(180/M_PI);
    }
}

void SpReact(SpTactics *t, const SpObservation *o, SpControls *out)
{
    unsigned now = o->tick;
    if (o->reply) {
        *out = (SpControls){o->pitch,o->yaw,{o->reply,0}};
        return;
    }
    if (!o->use) t->planted = 0;
    /* A fixed gun cannot dive to cover. Keep tracking the target. */
    if (o->mounted || o->driving) t->cover = 0;
    else if (o->warning) t->cover = now+14;
    if (now < t->retreat) {
        *out = (SpControls){0,o->yaw,"s"};
        return;
    }
    if (o->use && !t->planted && (!t->used || now-t->lastUse >= 12)) {
        t->used = 1;
        t->lastUse = now;
        /* Releasing the stance for even one command can start a
           stand-up transition over the lip of a trench. */
        const char *stance = strpbrk(out->keys,"cz");
        char key = stance ? *stance : o->prone ? 'z' : 0;
        *out = (SpControls){o->pitch,o->yaw,{'e',key,0}};
        if (o->plant) {
            t->planted = 1;
            t->retreat = now+28;
        }
        return;
    }
    int low = now < t->cover;
    int reload = o->armed && o->reserve && !o->reloading &&
                 (!o->clip || (o->canTopUp && !o->seen && o->clip < 4 && now-t->lastSeen > 12));
    if (low) {
        /* Back away while ducking, then stay low until the warning clears. */
        if (!t->walk) t->walk = now+9;
        *out = (SpControls){0,o->yaw,"z"};
        if (now < t->walk) strcpy(out->keys,"sc");
        else if (!o->seen) {
            /* Don't rise into fire just to scan faster. While the
               warning is up, only crouch to free a blocked turn. */
            const float turn = 8;
            if (!t->scan || now-t->scan >= 5) {
                float minimum = o->warning ? 1 : 5*turn*.5f;
                if (t->scan && fabsf(remainderf(o->yaw-t->scanYaw,360)) < minimum)
                    t->crouchUntil = now+8;
                t->scan = now;
                t->scanYaw = o->yaw;
            }
            if (now < t->crouchUntil) strcpy(out->keys,"c");
            out->yaw += turn;
        } else t->scan = 0;
    } else {
        t->walk = t->scan = t->crouchUntil = 0;
        /* Do not walk around a corner while unable to return fire. */
        if (o->reloading || reload) {
            int prone = o->prone || strchr(out->keys,'z');
            *out = (SpControls){o->pitch,o->yaw,{prone ? 'z' : 'c',0}};
        }
    }
    if (o->seen && o->armed && o->clip && !o->reloading) {
        out->pitch = o->aimPitch;
        out->yaw = o->aimYaw;
        /* Leave space to coast to a stop and stay outside the blast.
           Only a target already visible through the sight supplies range. */
        if (o->driving && o->armorRange > 0) {
            if (o->armorRange < 1200) EngageArmor(t,o,out);
            else {
                /* In the Crusader the muzzle passes about 39 units below
                   the sight. Aim at the upper hull on a long shot. */
                out->pitch -= (float)atan2(36,o->armorRange)*(float)(180/M_PI);
            }
            /* Mouse input changes the requested bearing immediately.
               Wait for the sight to follow it onto the hull before firing. */
            float yaw = fabsf(remainderf(out->yaw-o->barrelYaw,360));
            float pitch = fabsf(remainderf(out->pitch-o->barrelPitch,360));
            if (yaw > atan2(48,o->armorRange)*(180/M_PI) ||
                pitch > atan2(36,o->armorRange)*(180/M_PI)) {
                t->lastSeen = now;
                t->fire = 0;
                strcat(out->keys,"h");
                return;
            }
        }
        if (!low && !o->driving) {
            int crouch = strchr(out->keys,'c') != NULL, prone = strchr(out->keys,'z') != NULL;
            strcpy(out->keys,prone ? "z" : crouch ? "c" : "");
            if (!o->mounted) Reposition(t,o,out);
        }
        t->lastSeen = now;
        /* A prone turn can stop well short of the mouse command. Keep
           the sight up until the view has caught up with the soldier.
           Rise to a crouch if taking cover has pinned us to a wall. */
        if (o->prone && !o->mounted && fabsf(remainderf(o->aimYaw-o->yaw,360)) > 2) {
            if (low && !strcmp(out->keys,"z")) strcpy(out->keys,"c");
            strcat(out->keys,"h");
            t->fire = 0;
            return;
        }
        /* Count sighted ticks even while holding an automatic trigger. */
        ++t->fire;
        strcat(out->keys,!o->automatic && t->fire % 3 == 0 ? "h" : "hf");
    } else {
        t->fire = 0;
        /* Weapon selection can accompany the move into cover. */
        if (o->swap && !strpbrk(out->keys,"1234"))
            strcat(out->keys,o->swap == 2 ? "2" : "1");
        if (reload && !strchr(out->keys,'r')) strcat(out->keys,"r");
    }
}
