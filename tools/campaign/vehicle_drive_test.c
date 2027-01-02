/* The local VM receives the same input sample as the native scene. */
#include "probe.h"
#include "vehicle.h"
#undef NDEBUG
#include <assert.h>

#include "collision.h"

static SpRayHit ProbeLine(SpWorld *world, const float *from, const float *to, SpId ignore)
{
    SpRayHit hit = SpLine(world,from,to,ignore);
    if (getenv("COD2_CAMPAIGN_TRACE") && world->host->state.tick <= 2)
        fprintf(stderr,"Line %.2f %.2f %.2f -> %.2f %.2f %.2f fraction %.4f normal Z %.2f entity %u\n",
                from[0],from[1],from[2],to[0],to[1],to[2],hit.fraction,hit.normal[2],hit.surface.slot);
    return hit;
}

int SpVehicleDriveProbe(const char *script)
{
    SpSetLineTrace(ProbeLine);
    SpMission *m = SpMissionStart(script,NULL);
    assert(m && !m->stop);
    SpWorld *w = m->world;
    SpHost *h = w->host;
    SpId id = w->vehicle;
    SpEntity *e = SpResolve(h,id);
    assert(e && h->entities[0].parent.generation == id.generation);
    SpWheel wheels[32];
    assert(SpVehicleWheels(w,id,wheels) >= 14);
    printf("surface %s\n",VehicleTerrain(w,e->pose.origin));
    float start[3], yaw = e->pose.angles[1];
    memcpy(start,e->pose.origin,sizeof(start));
    for (unsigned i = 0; i < 50; ++i) {
        SpVehicleInput(127,i >= 10 && i < 20 ? 127 : 0,i == 2 || i == 45,0,0,yaw);
        assert(SpAdvance(h,SP_TICK_MS,SpMissionTick,NULL,NULL) && !m->stop);
        SpVehicleView view;
        assert(SpVehicleViewFor(w,id,&view));
        assert(SpPlayerAtGun(w));
        float aimPitch = 9, aimYaw = yaw+17;
        SpMountedAim(w,&aimPitch,&aimYaw);
        assert(!aimPitch && aimYaw == yaw);
        assert(SpMountedWeapon(w) && *SpMountedWeapon(w));
        assert(view.scroll > 0 && *view.sound[0] && *SpGunSound(w,id));
        printf("drive %u %a %a %a %a %a %a\n",i,e->pose.origin[0],e->pose.origin[1],
               e->pose.angles[1],view.speed,h->state.viewAngles[1],h->state.eye[2]);
    }
    assert(hypotf(e->pose.origin[0]-start[0],e->pose.origin[1]-start[1]) > 50);
    assert(fabsf(remainderf(e->pose.angles[1]-yaw,360)) > 1);
    assert(fabsf(remainderf(h->state.viewAngles[1]-yaw,360)) < .1f);
    assert(m->checkpoint && !strcmp(m->checkpoint,"second_shot"));
    /* Frozen controls ignore a new target and use the actual sight
       when the script hands the gun back to the player. */
    m->inventory.frozen = 1;
    SpVehicleInput(0,0,0,0,22,yaw+47);
    float pitch = 22, heading = yaw+47;
    SpMountedAim(w,&pitch,&heading);
    assert(pitch == h->state.viewAngles[0] && heading == h->state.viewAngles[1]);
    SpMissionFinish();
    return 0;
}
