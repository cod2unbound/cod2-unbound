/* Observation and steering for the local SDL test. No notifications,
   teleportation, script variables, hidden trigger searches or aim targets
   from the squad's internal awareness. */
#include "probe.h"
#include "drive.h"
#include "vehicle.h"
#include "actor_vm.h"
#include "collision.h"
#include "overlay.h"
#include "arms.h"
#include "find_text.h"

static struct {
    Nav *graph;
    refdef_t camera;
    float lens;
    SpTactics tactics;
    SpDetour detour;
    SpWalkProgress progress;
    SpLeg legs[1024];
    unsigned count, current, stuck, lastPlan, sample;
    int node, from, goal, avoid;
    vec3_t previous, anchor, planned;
    int walking;
} driver;

int SpDriveStart(Nav *g)
{
    driver.graph = g;
    driver.node = driver.from = driver.goal = driver.avoid = -1;
    const char *p = getenv("COD2_CAMPAIGN_ROUTE");
    while (p && *p) {
        if (driver.count == sizeof(driver.legs)/sizeof(driver.legs[0])) return 0;
        SpLeg *leg = driver.legs+driver.count++;
        int bytes = 0;
        if (*p == '!') {
            leg->sustain = 1;
            ++p;
        }
        if (!strncmp(p,"@face ",6)) {
            leg->face = 1;
            p += 6;
        } else if (*p == '@') {
            if (sscanf(p,"@%2u%n",&leg->sight,&bytes) != 1 || p[bytes] != ' ' ||
                !leg->sight || leg->sight > 72) return 0;
            p += bytes+1;
            bytes = 0;
            if (driver.count == 1 || leg[-1].sight != leg->sight)
                fprintf(stderr,"Drive sight %u from leg %u\n",leg->sight,driver.count-1);
        }
        if (*p == '^') {
            if (sscanf(p,"^%f %f%n",&leg->yaw,&leg->pitch,&bytes) != 2 || p[bytes] != ' ' ||
                !(fabsf(leg->yaw) <= 360 && fabsf(leg->pitch) <= 85)) return 0;
            leg->facing = 1;
            p += bytes+1;
            bytes = 0;
        }
        unsigned slot = 0;
        if (sscanf(p,"%u %u %f %f %f %f %11[.a-z1-4];%n",&slot,&leg->ticks,
                   leg->point,leg->point+1,leg->point+2,&leg->radius,leg->keys,&bytes) != 7 ||
            !bytes || !isfinite(leg->point[0]+leg->point[1]+leg->point[2]+leg->radius)) return 0;
        p += bytes;
        if (leg->facing && ((leg->ticks && leg->radius) || strpbrk(leg->keys,"wasd"))) return 0;
        if (slot) {
            unsigned i = 0;
            while (i < g->count && g->nodes[i].id.slot != slot) ++i;
            if (i == g->count) {
                fprintf(stderr,"Not a path node: %u\n",slot);
                return 0;
            }
            leg->node = slot;
            memcpy(leg->point,g->nodes[i].pos,sizeof(vec3_t));
        }
    }
    return 1;
}

void SpDriveCamera(const refdef_t *camera)
{
    driver.camera = *camera;
    driver.lens = SpArmsZoom(&driver.camera);
}

static float Bearing(const float *a, const float *b)
{
    return SpDriveAngle(b[1]-a[1],b[0]-a[0]);
}

static float Elevation(const float *eye, const float *point)
{
    return SpDriveAngle(eye[2]-point[2],(float)hypot(point[0]-eye[0],point[1]-eye[1]));
}

static int Screened(SpWorld *w, SpId target, const float *eye, const float *to)
{
    for (unsigned i = 1; i < w->host->count; ++i) {
        const SpEntity *e = w->host->entities+i;
        SpVehicleView v;
        if (!e->visible || i == target.slot || i == w->vehicle.slot ||
            !SpVehicleViewFor(w,e->pose.id,&v)) continue;
        const float *p = e->pose.origin;
        vec3_t hull = {p[0],p[1],p[2]+v.suspension[0]};
        if (SpDriveScreened(eye,to,hull)) return 1;
    }
    return 0;
}

static int VisiblePart(SpWorld *w, SpId me, SpId target, const float *point)
{
    const refdef_t *c = &driver.camera;
    if (!SpInFrame(c->vieworg,c->viewaxis[0],point,c->fov_x,c->fov_y,driver.lens) ||
        !SpDriveSight(w,c->vieworg,point,me) || SpVisibility(c->vieworg,point) < .2f)
        return 0;
    /* A prop can pass the visibility trace and still stop the bullet. */
    SpRayHit hit = SpLine(w,c->vieworg,point,me);
    int part = SpWeaponTrace(&hit,c->vieworg,point,me,0);
    return hit.surface.generation == target.generation ? part : 0;
}

/* Only return a screen direction after the ray actually intersects the
   rendered uniform. The nearest animated body wins, including friends. */
static void Observe(SpMission *m, SpObservation *o)
{
    const refdef_t *c = &driver.camera;
    const SpLeg *leg = driver.current < driver.count ? driver.legs+driver.current : NULL;
    if (!c->width || !SpDriveScan(o,leg)) return;
    SpWorld *w = m->world;
    SpHost *h = w->host;
    SpId me = h->entities[0].pose.id;
    float range = SpDriveRange(m->fog,m->cullDistance);
    /* A distant wave can consume every magazine without threatening the
       approach. Engage at about 5% of the picture height for a standing
       silhouette. Looking through a scope naturally extends this range. */
    if (!o->driving && !o->warning && c->fov_y > 0)
        range = fminf(range,32.f/(.05f*(float)tan(c->fov_y*(M_PI/360))));
    float best = range*range;
    for (unsigned i = 1; i < h->count; ++i) {
        const SpEntity *e = h->entities+i;
        /* From the tank, look for visible opposing armour and artillery.
           A distant infantryman is not a reason to stop the formation. */
        if (o->driving) {
            SpVehicleView v;
            if (!e->visible || !SpDriveArmor(SpRead(w->records+i,"model")) ||
                !SpVehicleViewFor(w,e->pose.id,&v) || v.wreck) continue;
            vec3_t q = {e->pose.origin[0],e->pose.origin[1],e->pose.origin[2]+v.suspension[0]+36};
            float d = NavDistance2(c->vieworg,q);
            if (d >= best || !SpInFrame(c->vieworg,c->viewaxis[0],q,c->fov_x,c->fov_y,driver.lens) ||
                SpLineMask(w,c->vieworg,q,me,0x00801803).fraction < 1 ||
                SpVisibility(c->vieworg,q) < .2f) continue;
            SpRayHit hit = {.fraction=1};
            if (SpWeaponTrace(&hit,c->vieworg,q,me,0) || Screened(w,e->pose.id,c->vieworg,q)) continue;
            best = d;
            o->armorRange = sqrtf(d);
            o->seen = 1;
            o->aimYaw = Bearing(c->vieworg,q);
            o->aimPitch = Elevation(c->vieworg,q);
            continue;
        }
        const SpCastMember *a = m->actors[i];
        if (!e->visible || !a || a->id.generation != e->pose.id.generation ||
            !a->body || !SpFindText(a->body,"character_german") ||
            SpDriveSurrender(a->motion.animation)) continue;
        const float *p = e->pose.origin;
        /* Test the silhouette, including crouching or prone soldiers.
           The rendered feet can settle below an elevated path node.
           Continue down through the visible pose in that case. */
        vec3_t feet;
        if (e->parent.generation && a->scripted && m->settleActor) {
            m->settleActor(a->id,feet);
            p = feet;
        }
        vec3_t q;
        unsigned sight = leg && !o->mounted ? leg->sight : 0;
        for (unsigned k = 0; SpDriveSample(p,c->viewaxis[1],k,o->warning,sight,q); ++k) {
            float d = NavDistance2(c->vieworg,q);
            if (d >= best) continue;
            int part = VisiblePart(w,me,a->id,q);
            if (!part) continue;
            if (leg && leg->face && !o->mounted && part == HITLOC_HELMET) {
                /* Keep the original point if only the helmet is visible. */
                for (int drop = 3; drop <= 12; drop += 3) {
                    vec3_t lower = {q[0],q[1],q[2]-drop};
                    int region = VisiblePart(w,me,a->id,lower);
                    if (region != HITLOC_HEAD && region != HITLOC_NECK) continue;
                    float range2 = NavDistance2(c->vieworg,lower);
                    if (range2 < best) {
                        q[2] = lower[2];
                        d = range2;
                    }
                    break;
                }
            }
            best = d;
            o->seen = 1;
            o->aimYaw = Bearing(c->vieworg,q);
            o->aimPitch = Elevation(c->vieworg,q);
            break;
        }
    }
}

/* The compass gives a bearing, not a range or a floor number. Project
   that bearing onto the local graph and refresh as the player moves. */
static int Compass(SpMission *m, const float *p, float *to, unsigned turn)
{
    const SpPresentation *ui = &m->display;
    SpHost *h = m->world->host;
    for (int j = -1; j < SP_OBJECTIVES; ++j) {
        int i = j < 0 ? ui->current : j;
        if (i < 0 || i >= SP_OBJECTIVES) continue;
        const SpObjective *o = ui->objectives+i;
        if ((j >= 0 && !o->additional && o->ringUntil <= h->state.tick) ||
            !*o->state || !strcmp(o->state,"invisible") || !strcmp(o->state,"empty") ||
            !strcmp(o->state,"done")) continue;
        const float *q = o->positioned ? o->location : NULL;
        if (o->entity.generation) {
            SpEntity *e = SpResolve(h,o->entity);
            q = e && e->visible ? e->pose.origin : NULL;
        }
        /* In a tank, steer toward the live compass dots. The original
           rally point remains on the HUD after the column moves on. */
        if (SpResolve(h,m->world->vehicle) && o->markers) q = NULL;
        if (!q) {
            int k = SpDriveMarker(o->markers,turn);
            if (k >= 0) q = o->points[k];
        }
        if (!q) continue;
        float a = Bearing(h->state.eye,q)*(M_PI/180);
        to[0] = p[0]+768*(float)cos(a);
        to[1] = p[1]+768*(float)sin(a);
        to[2] = p[2];
        return 1;
    }
    return 0;
}

static int Near(const float *p, const float *q, float r)
{
    return (float)hypot(q[0]-p[0],q[1]-p[1]) <= r && fabsf(p[2]-q[2]) < 72;
}

/* Find an entry point reachable on foot and the connected point nearest
   the desired bearing. Use the existing weighted route between them. */
static void Plan(Nav *g, NavAgent agent, const float *p, const float *to, unsigned now)
{
    int queue[8192], root[8192];
    unsigned tail = 0;
    driver.node = driver.from = driver.goal = -1;
    driver.lastPlan = now;
    for (int i = 0; i < 3; ++i) driver.planned[i] = to[i]-p[i];
    if (g->count > 8192) return;
    for (unsigned i = 0; i < g->count; ++i) {
        const float *q = g->nodes[i].pos;
        root[i] = -1;
        if (NavDistance2(p,q) > 240*240 || !NavAllowed(g,i,agent) ||
            (!Near(p,q,22) && g->trace(g->context,p,q,NAV_PLAYER|NAV_STAND))) continue;
        root[i] = i;
        queue[tail++] = i;
    }
    float best = 1e30f;
    for (unsigned k = 0; k < tail; ++k) {
        int i = queue[k];
        const NavNode *n = g->nodes+i;
        float d = NavDistance2(n->pos,to);
        if (d < best) {
            driver.node = root[i];
            driver.goal = i;
            best = d;
        }
        for (unsigned j = 0; j < n->count; ++j) {
            unsigned next = g->links[n->first+j].to;
            if (root[next] >= 0 || !NavOpen(g,i,next,agent)) continue;
            root[next] = root[i];
            queue[tail++] = next;
        }
    }
}

static void Steer(const float *p, const float *to, unsigned now, int compass, SpControls *out)
{
    Nav *g = driver.graph;
    NavAgent a = {g->world->host->entities[0].pose.id,NAV_ALLY,NAV_ANY|NAV_PLAYER,driver.avoid};
    if (driver.stuck == 16 || SpDriveLoop(&driver.progress,p,driver.walking)) {
        driver.avoid = a.avoid = driver.node;
        driver.lastPlan = 0;
    }
    if (!Near(p,to,64) && g->trace(g->context,p,to,NAV_PLAYER|NAV_STAND)) {
        if (!driver.lastPlan || (compass && SpDriveTurn(driver.planned,p,to)) ||
            (driver.node < 0 && now-driver.lastPlan >= 20) ||
            (driver.node >= 0 && !NavAllowed(g,driver.node,a))) Plan(g,a,p,to,now);
        while (driver.node >= 0 && SpDriveAtNode(g,p,g->nodes[driver.node].pos,24,
                                               NavEdge(g,driver.from,driver.node))) {
            int next = driver.node == driver.goal ? -1 : NavNext(g,driver.node,driver.goal,a,NULL);
            driver.from = driver.node;
            driver.node = next;
        }
        if (driver.node >= 0) {
            to = g->nodes[driver.node].pos;
            const NavLink *edge = NavEdge(g,driver.from,driver.node);
            if (edge && edge->ladder) out->pitch = to[2] > p[2] ? -55 : 55;
            if (edge && edge->wallHop) strcat(out->keys,"x");
            else if (edge && edge->playerStances && !(edge->playerStances & NAV_STAND))
                strcat(out->keys,edge->playerStances & NAV_CROUCH ? "c" : "z");
        }
    } else {
        driver.lastPlan = 0;
        driver.node = -1;
    }
    out->yaw = Bearing(p,to);
}

static int FollowingPath(const SpLeg *leg)
{
    return !leg->ticks && leg->radius < 0;
}

static void Travel(SpMission *m, const float *p, unsigned now, SpControls *out)
{
    SpHost *h = m->world->host;
    SpEntity *tank = SpResolve(h,m->world->vehicle);
    if (tank && tank != SpResolve(h,h->entities[0].parent)) tank = NULL;
    while (driver.current < driver.count) {
        SpLeg *leg = driver.legs+driver.current;
        /* Radius zero reserves a stretch of ordinary compass navigation.
           With no deadline it ends on Use at a Plant prompt below. */
        if (!leg->radius) {
            if (!leg->ticks || now < leg->ticks) break;
            driver.lastPlan = 0;
        } else if (leg->ticks) {
            /* A negative radius marks a fixed point in the route.
               Recompute the mouse turn as the camera moves. */
            if (leg->radius < 0) {
                if (!driver.camera.width) return;
                out->yaw = Bearing(driver.camera.vieworg,leg->point);
                out->pitch = Elevation(driver.camera.vieworg,leg->point);
            } else if (leg->point[2] == -1) {
                /* Reached a move after a waypoint. Start next tick. */
                return;
            } else if (leg->point[2]) {
                /* Watch a compass bearing at the requested elevation.
                   With no dot, wait in place and spend the input tick. */
                vec3_t to;
                if (!Compass(m,p,to,now/(5000/SP_TICK_MS))) {
                    if (!--leg->ticks) ++driver.current;
                    return;
                }
                out->yaw = Bearing(p,to);
                out->pitch = leg->point[1];
            } else {
                out->yaw = leg->point[0];
                out->pitch = leg->point[1];
            }
            strcpy(out->keys,leg->keys);
            char *fire = strchr(out->keys,'f');
            if (fire && leg->radius < 0) {
                /* The point is scenery. Hold fire when a soldier crosses
                   the sight, but let the timed input keep running. */
                SpRayHit hit = {.fraction=1};
                int blocked = SpWeaponTrace(&hit,driver.camera.vieworg,leg->point,h->entities[0].pose.id,0);
                if (blocked) memmove(fire,fire+1,strlen(fire));
            }
            if (!--leg->ticks) ++driver.current;
            return;
        }
        int reached = leg->node ? SpDriveAtNode(driver.graph,p,leg->point,leg->radius,NULL)
                                : Near(p,leg->point,fabsf(leg->radius));
        if (leg->radius && !reached) {
            /* An untimed negative radius asks for a walking path to a
               fixed destination, independent of the compass bearing. */
            if (FollowingPath(leg)) {
                strcpy(out->keys,"w");
                Steer(p,leg->point,now,0,out);
                break;
            }
            int coast = !tank && !strcmp(leg->keys,".") && SpDriveCoast(driver.previous,p,leg->point);
            SpLeg walk = *leg;
            if (tank || driver.stuck >= 8) walk.facing = 0;
            SpDriveWalk(&walk,Bearing(p,leg->point),coast,out);
            break;
        }
        if (leg->radius < 0) driver.lastPlan = 0;
        fprintf(stderr,"Drive leg %u reached at %u\n",++driver.current,now);
    }
    if (driver.current == driver.count || !driver.legs[driver.current].radius) {
        vec3_t dest;
        if (!Compass(m,p,dest,0)) {
            out->yaw += 4;
            return;
        }
        strcpy(out->keys,"w");
        if (tank) out->yaw = Bearing(p,dest);
        else Steer(p,dest,now,1,out);
    }
    if (tank) {
        SpDriveTank(&driver.detour,now,driver.stuck,tank->pose.angles[1],out);
        return;
    }
    if (driver.current < driver.count && driver.legs[driver.current].radius <= 0)
        SpDrivePathView(driver.legs+driver.current,driver.stuck,out);
    if (driver.stuck >= 8) {
        strcat(out->keys,(now/16)%2 ? "a" : "d");
        if (!(driver.stuck%12)) strcat(out->keys,"x");
        else if (!strpbrk(out->keys,"cz")) strcat(out->keys,driver.stuck%48 < 24 ? "c" : "z");
    }
}

void SpDriveInput(SpMission *m, const SpPlayer *player, char *line, size_t size)
{
    NavCheckPlayerLinks(driver.graph);
    SpHost *h = m->world->host;
    const float *p = h->entities[0].pose.origin;
    unsigned now = h->state.tick;
    const SpInventory *inv = &m->inventory;
    SpObservation o = {.tick=now,.pitch=player->input.pitch,.yaw=player->input.yaw};
    o.prone = SpPlayerProne(player);
    if (*m->display.menu)
        o.reply = !strcmp(m->display.menu,"moscow_difficulty") ? '1'+m->display.skill : 'n';
    const char *hint = SpUseHint(m->world);
    o.use = hint != NULL;
    o.plant = hint && SpFindText(hint,"PLANT");
    for (int i = 0; i < SP_HUD; ++i) {
        const SpHud *e = m->display.hud+i;
        if (e->used && e->alpha > 0 && (!strcmp(e->shader,"overlay_low_health") ||
            !strcmp(e->text,"GAME_GET_TO_COVER"))) o.warning = 1;
    }
    if (SpPlayerAtGun(m->world)) {
        /* The mount supplies its own ammunition and controls its cooldown. */
        SpEntity *tank = SpResolve(h,m->world->vehicle);
        o.mounted = 1;
        o.driving = tank && tank == SpResolve(h,h->entities[0].parent);
        o.barrelPitch = h->state.viewAngles[0];
        o.barrelYaw = h->state.viewAngles[1];
        o.armed = o.clip = 1;
    } else if (inv->current && !inv->disabled && !SpUsingBinoculars(inv->weaponState)) {
        o.armed = 1;
        o.clip = inv->items[inv->current].clip;
        o.reserve = inv->items[inv->current].reserve;
        o.reloading = inv->reloading;
        o.canTopUp = SpArmsCanTopUp(inv->current);
        if (driver.current < driver.count && driver.legs[driver.current].sustain && m->definition) {
            const WeaponDef *gun = m->definition(inv->current);
            o.automatic = gun && gun->weapType == WEAPTYPE_BULLET && !gun->bSemiAuto && !gun->bBoltAction;
        }
    }
    if (now || o.mounted) SpDriveFacing(&o,h->state.viewAngles);
    SpControls out = {0,o.yaw,""};
    /* Judge horizontal progress across several steps. A jump or a
       repeated slide back down a ledge can move the camera each tick. */
    if (!driver.walking || (float)hypot(p[0]-driver.anchor[0],p[1]-driver.anchor[1]) >= 12) {
        driver.sample = now;
        memcpy(driver.anchor,p,sizeof(vec3_t));
    }
    driver.stuck = now-driver.sample;
    Observe(m,&o);
    if (!o.mounted && SpReposition(&driver.tactics,&o)) o.seen = 0;
    /* Aiming pauses travel. Keep the requested stance while firing
       instead of standing up in the doorway where we spotted someone. */
    if ((o.seen || o.use || o.reloading) && driver.current < driver.count) {
        const char *stance = strpbrk(driver.legs[driver.current].keys,"cz");
        if (stance) out.keys[0] = *stance;
    }
    int moving = !inv->frozen && SpDriveMove(driver.legs,driver.count,&driver.current,&o,&out);
    if (moving) driver.lastPlan = 0;
    else if (!o.reply && (o.mounted || !o.warning) && (!o.use || driver.tactics.used) &&
        (o.driving || !o.seen || (!o.clip && !o.reserve)) && !o.reloading &&
        now >= driver.tactics.retreat && (o.mounted || now >= driver.tactics.cover) && !inv->frozen) Travel(m,p,now,&out);
    memcpy(driver.previous,p,sizeof(vec3_t));
    if (o.armed && !o.clip && !o.reserve && !o.reply && !o.use)
        o.swap = SpDriveSwap(inv);
    if (!moving) SpReact(&driver.tactics,&o,&out);
    /* A use prompt may be reached just outside the requested radius.
       Finish the approach before backing up, or the next leg of the
       test walks straight back to the lit charge. */
    if (o.plant && out.keys[0] == 'e' && driver.current < driver.count) {
        const SpLeg *leg = driver.legs+driver.current;
        if (!leg->ticks && (!leg->radius || Near(p,leg->point,160))) {
            ++driver.current;
            driver.lastPlan = 0;
        }
    }
    driver.detour.turning = o.driving && strpbrk(out.keys,"ad") && !strpbrk(out.keys,"ws");
    const SpLeg *active = driver.current < driver.count ? driver.legs+driver.current : NULL;
    driver.walking = strchr(out.keys,'w') || (active && active->facing && strpbrk(out.keys,"asd"));
    if (!driver.walking || o.driving || (active && active->radius && !FollowingPath(active)))
        driver.progress.steps = 0;
    float scale = fmaxf(.01f,.1f*SpShockSensitivity(&m->display));
    int dx = (int)lroundf(remainderf(o.yaw-out.yaw,360)/scale);
    int dy = (int)lroundf((out.pitch-o.pitch)/(m->display.inverted ? -scale : scale));
    snprintf(line,size,"%u %d %d %s;",now,dx,dy,*out.keys ? out.keys : ".");
    if (!(now%20) || o.seen || o.use || o.warning)
        fprintf(stderr,"Drive %u at %.1f %.1f %.1f leg %u node %d stuck %u look %.1f %.1f keys %s seen %d warning %d ammo %d/%d hint %s\n",
                now,p[0],p[1],p[2],driver.current,driver.node,driver.stuck,out.yaw,out.pitch,
                *out.keys ? out.keys : ".",o.seen,o.warning,o.clip,o.reserve,hint ? hint : "-");
}
