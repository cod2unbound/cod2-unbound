/* Policy for the check window. Deliberately independent of the VM,
   the actor list, combat results and the player's numerical health. */
#ifdef CAMPAIGN_WINDOW
#include "probe.h"
#endif
#include "drive.h"
#include <math.h>
#include <string.h>

float SpDriveAngle(float y, float x)
{
    /* Match vehicle bearings: round the double-precision angle once
       before converting radians to degrees. */
    return (float)atan2(y,x)*(180/M_PI);
}

float SpDriveRange(const float *fog, float cull)
{
    float range = cull > 0 ? fminf(cull,8192) : 8192;
    /* In exponential fog the end field is a placeholder. Use the same
       minimum transmission as the campaign smoke visibility check. */
    if (fog[2] > 0 && fog[2] < 1) return fminf(range,-(float)log(.2f)/fog[2]);
    return fog[1] > fog[0] ? fminf(range,fog[1]) : range;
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

void SpReact(SpTactics *t, const SpObservation *o, SpControls *out)
{
    unsigned now = o->tick;
    if (o->reply) {
        *out = (SpControls){o->pitch,o->yaw,{o->reply,0}};
        return;
    }
    if (!o->use) t->planted = 0;
    if (o->warning) t->cover = now+14;
    if (now < t->retreat) {
        *out = (SpControls){0,o->yaw,"s"};
        return;
    }
    if (o->use && !t->planted && (!t->used || now-t->lastUse >= 12)) {
        t->used = 1;
        t->lastUse = now;
        *out = (SpControls){o->pitch,o->yaw,"e"};
        if (o->plant) {
            t->planted = 1;
            t->retreat = now+28;
        }
        return;
    }
    int low = now < t->cover;
    int reload = o->armed && o->reserve && !o->reloading &&
                 (!o->clip || (!o->seen && o->clip < 4 && now-t->lastSeen > 12));
    if (low) {
        /* Back away while ducking, then stay low until the warning clears. */
        if (!t->walk) t->walk = now+9;
        *out = (SpControls){0,o->yaw,"z"};
        if (now < t->walk) strcpy(out->keys,"sc");
        else if (!o->seen) {
            /* The prone hull can prevent a turn against a wall. Compare
               the resulting view with the start of the scan, then
               briefly rise to one knee if it has barely moved. */
            if (!t->scan || fabsf(remainderf(o->yaw-t->scanYaw,360)) >= 4) {
                t->scan = now;
                t->scanYaw = o->yaw;
            } else if (now-t->scan >= 5) {
                t->crouchUntil = now+8;
                t->scan = 0;
            }
            if (now < t->crouchUntil) strcpy(out->keys,"c");
            out->yaw += 8;
        } else t->scan = 0;
    } else {
        t->walk = t->scan = t->crouchUntil = 0;
        /* Do not walk around a corner while unable to return fire. */
        if (o->reloading || reload) *out = (SpControls){o->pitch,o->yaw,"c"};
    }
    if (o->seen && o->armed && o->clip && !o->reloading) {
        t->lastSeen = now;
        out->pitch = o->aimPitch;
        out->yaw = o->aimYaw;
        if (!low) {
            int crouch = strchr(out->keys,'c') != NULL, prone = strchr(out->keys,'z') != NULL;
            strcpy(out->keys,prone ? "z" : crouch ? "c" : "");
        }
        /* Release regularly so a semi-automatic weapon can fire again. */
        strcat(out->keys,t->fire++ % 3 == 2 ? "h" : "hf");
    } else {
        t->fire = 0;
        if (reload && !strchr(out->keys,'r')) strcat(out->keys,"r");
    }
}
