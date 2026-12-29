#ifndef CAMPAIGN_CALLS_FLIGHT_H
#define CAMPAIGN_CALLS_FLIGHT_H
#include "collision.h"
#include "player.h"

/* Identical discrete gravity, collision hull and material response for the
   window and the walking probe. Both run one step per simulation tick. */
static inline int CallsLaunch(SpMission *m, int index, const float *from,
                              const float *to, float fuse, float speed, float baseFuse, int gravity)
{
    float distance = hypotf(to[0]-from[0],to[1]-from[1]);
    if (speed <= 0) return 0;
    float dt = SP_TICK_MS*.001f;
    float time = dt*fmaxf(5,ceilf(distance/(.8f*speed*dt)));
    SpHost *h = m->world->host;
    for (unsigned i = 0; i < SP_PROJECTILES; ++i) {
        SpProjectile *g = m->projectiles+i;
        if (g->index || g->id.generation) continue;
        g->index = index;
        g->until = h->state.tick+(unsigned)ceilf((fuse > 0 ? fuse : baseFuse)/dt);
        memcpy(g->origin,from,sizeof(g->origin));
        for (int j = 0; j < 3; ++j) g->velocity[j] = (to[j]-from[j])/time;
        g->velocity[2] += .5f*gravity*(time+dt);
        fprintf(stderr,"Script throw %s tick %u flight %.2f\n",m->inventory.items[index].name,h->state.tick,time);
        return 1;
    }
    return 0;
}

static inline void CallsAdvanceFlight(SpPlayer *p, SpProjectile *g, int i,
                                      const float *parallel, const float *perpendicular)
{
    vec3_t to, mins = {-1,-1,-1}, maxs = {1,1,1};
    float dt = SP_TICK_MS * .001f;
    g->velocity[2] -= p->ps.gravity * dt;
    for (int j = 0; j < 3; j++)
        to[j] = g->origin[j] + dt*g->velocity[j];
    trace_t tr = {0};
    SpTrace(p->scene, &tr, g->origin, to, mins, maxs, 0x2806831);
    float speed = 0;
    for (int j = 0; j < 3; j++) {
        g->origin[j] += tr.fraction*(to[j]-g->origin[j]);
        if (tr.fraction < 1) speed += g->velocity[j]*tr.normal[j];
    }
    if (getenv("COD2_CAMPAIGN_TRACE") && (fabsf(g->velocity[0])+fabsf(g->velocity[1]) > 150))
        fprintf(stderr,"Flight %u %d %.1f %.1f %.1f %.2f\n",p->scene->host->state.tick,i,
                g->origin[0],g->origin[1],g->origin[2],tr.fraction);
    if (tr.fraction < 1) {
        unsigned surface = (tr.surfaceFlags >> 20) & 31;
        if (surface >= 23) surface = 0;
        for (int j = 0; j < 3; j++) {
            float normal = tr.normal[j]*speed;
            g->velocity[j] = (g->velocity[j]-normal)*parallel[surface]
                           - normal*perpendicular[surface];
        }
    }
}
#endif
