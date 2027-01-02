#include "picture.h"
/* Native scene adapter. Keep render objects and the dust history out of
   the VM, including their lifetime when an entity slot gets reused. */
#include "probe.h"
#include "vehicle_view.h"
#include "collision.h"
#include "PC/cgame_mp/cg_local.h"

extern XModel *CL_RegisterModel(const char *);
extern MaterialHandle CL_RegisterMaterial(const char *, int);
extern void DObjCreate(DObjModel_s *, unsigned, XAnimTree *, char *, unsigned);
extern void DObjFree(DObj *);
extern int CL_DObjCreateSkelForBones(const DObj *, int *, int);
extern qboolean DObjSetControlTagAngles(const DObj *, int *, unsigned, float *);
extern void DObjCalcAnim(const DObj *, int *), DObjCalcSkel(const DObj *, int *);
extern unsigned SL_FindString(const char *);
extern void AnglesToAxis(const float *, vec3_t *);
extern GfxEntity *R_AddRefEntityToScene(const GfxEntity *, GfxModel, const centity_t *);
extern void R_SkinGfxEntityDelayed(GfxEntity *);
extern void CG_ImpactMark(MaterialHandle, const float *, const float *, float, const float *, float);
extern snd_alias_t *Com_PickSoundAlias(const char *);
extern int SND_PlaySoundAlias(const snd_alias_t *, int, const float *, int, snd_alias_system_t);
extern void SND_UpdateLoopingSounds(void);
extern int SND_PlayBlendedSoundAliases(const snd_alias_t *, const snd_alias_t *, float, int,
                                        const float *, int, snd_alias_system_t);
extern const char *Com_GetSoundFileName(const snd_alias_t *);
extern Bool SND_Is3DChannelFree(int), SND_IsStreamChannelFree(int);
extern struct snd_local_t g_snd;

typedef struct {
    SpId id;
    DObj object;
    XModel *model;
    SpWheel wheels[32];
    unsigned count, tags[32], turret, barrel;
    float trail, lastYaw, lastGun, left, right;
    int spinning;
    unsigned tick;
    SpVehicleView previous, current;
} Chassis;

typedef struct {
    vec3_t origin, direction;
    const char *name;
} VehicleFx;

static struct {
    Chassis **bySlot;
    MaterialHandle track;
    VehicleFx effects[SP_COMMANDS];
    unsigned pending, models, bones, marks, particles, shots, engines;
    int check, guns;
    float heading;
} scene;

static void QueueFx(const char *name, const float *position, const float *direction)
{
    if (!name || scene.pending == SP_COMMANDS) return;
    VehicleFx *fx = &scene.effects[scene.pending++];
    fx->name = name;
    memcpy(fx->origin,position,sizeof(fx->origin));
    float length = sqrtf(direction[0]*direction[0]+direction[1]*direction[1]+direction[2]*direction[2]);
    for (int i = 0; i < 3; ++i) fx->direction[i] = length ? direction[i]/length : (i == 2);
}

void SpVehicleEffects(SpWorld *world, const SpFrame *frame)
{
    for (unsigned i = 0; i < frame->commands; ++i) {
        const SpCommand *c = frame->events+i;
        if (!strcmp(c->name,"turret_fire"))
            QueueFx(SpGunFlash(world,c->source),c->point,c->direction);
    }
}

/* Use the same scheduler pump as player weapons so a grenade and a
   cannon firing together advance the effects clock exactly once. */
void SpVehicleStartFx(void)
{
    /* The chassis queues trails after the effects pass. Leave them
       for the next step even when this step has more pictures. */
    if (!spDrawTime.first) return;
    extern EffectTemplate *FX_RegisterEffect(const char *);
    extern void FX_PlayEffect(EffectTemplate *, const float *, const float *);
    for (unsigned i = 0; i < scene.pending; ++i) {
        VehicleFx *fx = scene.effects+i;
        EffectTemplate *effect = FX_RegisterEffect(fx->name);
        if (!effect) continue;
        FX_PlayEffect(effect,fx->origin,fx->direction);
        if (!strncmp(fx->name,"fx/dust/",8)) ++scene.particles;
    }
    scene.pending = 0;
}

static const char *Dust(void)
{
    const char *map = getenv("COD2_CAMPAIGN_MAP");
    if (map && (!strcmp(map,"libya") || !strcmp(map,"88ridge")))
        return "fx/dust/tread_dust_libya.efx";
    if (map && !strcmp(map,"elalamein")) return "fx/dust/tread_dust_elalamein.efx";
    return "fx/dust/tread_dust_brown.efx";
}

static SpPose ChassisPose(const SpPose *pose, const SpVehicleView *v)
{
    SpPose body = *pose;
    body.origin[2] += v->suspension[0];
    body.angles[0] += v->suspension[1];
    body.angles[2] += v->suspension[2];
    return body;
}

static void Trails(SpWorld *world, Chassis *car, const SpPose *pose, const SpVehicleView *view,
                   const vec3_t *axes)
{
    unsigned tick = world->host->state.tick;
    if (view->burning) {
        vec3_t fire;
        for (int j = 0; j < 3; ++j)
            fire[j] = pose->origin[j]-axes[0][j]*50+axes[2][j]*65;
        if (tick%10 == 1) QueueFx("fx/fire/tank_fire_engine.efx",fire,(vec3_t){0,0,1});
    }
    if (!car->count || fabsf(view->distance-car->trail) < 14) return;
    car->trail = view->distance;
    for (int side = -1; side <= 1; side += 2) {
        const SpWheel *contact = NULL;
        for (unsigned i = 0; i < car->count; ++i) {
            SpWheel *candidate = car->wheels+i;
            if (candidate->center[1]*side <= 0) continue;
            if (!contact || candidate->center[0] < contact->center[0]) contact = candidate;
        }
        if (!contact) continue;
        vec3_t high, low, point = {0};
        for (int j = 0; j < 3; ++j) {
            high[j] = pose->origin[j]+contact->center[0]*axes[0][j]+contact->center[1]*axes[1][j];
            low[j] = high[j];
        }
        high[2] += 48;
        low[2] -= 64;
        trace_t hit;
        SpTrace(world,&hit,high,low,point,point,0x02810011);
        if (hit.startsolid || hit.fraction >= 1 || hit.normal[2] < .6f) continue;
        high[2] -= 112*hit.fraction;
        if (scene.track) {
            const float color[] = {.65f,.56f,.44f,.56f};
            MarkPoly *last = cg->activeMarkPolys.nextMark;
            CG_ImpactMark(scene.track,high,hit.normal,pose->angles[1],color,view->scroll ? 14 : 9);
            if (last != cg->activeMarkPolys.nextMark) ++scene.marks;
        }
        high[2] += 6;
        if (fabsf(view->speed) > 3) QueueFx(Dust(),high,hit.normal);
    }
}

static void BuildRig(SpWorld *world, Chassis *car, const SpPose *pose, XModel *model)
{
    if (car->model) DObjFree(&car->object);
    *car = (Chassis){.id=pose->id,.model=model,.lastYaw=pose->angles[1]};
    DObjModel_s part = {.model=model};
    DObjCreate(&part,1,NULL,(char *)&car->object,0);
    car->count = SpVehicleWheels(world,pose->id,car->wheels);
    for (unsigned i = 0; i < car->count; ++i)
        car->tags[i] = SL_FindString(car->wheels[i].name);
    car->turret = SL_FindString("tag_turret");
    car->barrel = SL_FindString("tag_barrel");
    ++scene.models;
}

static void PoseRig(Chassis *car, const SpPose *pose, const SpVehicleView *v)
{
    int bits[4] = {-1,-1,-1,-1};
    DObj *obj = &car->object;
    if (CL_DObjCreateSkelForBones(obj,bits,0)) return;
    /* Differential travel also rotates the two sides during a pivot. */
    float turn = remainderf(pose->angles[1]-car->lastYaw,360)*(float)(M_PI/180);
    car->lastYaw = pose->angles[1];
    car->left -= turn;
    car->right += turn;
    for (unsigned i = 0; i < car->count; ++i) {
        SpWheel *wheel = car->wheels+i;
        if (!car->tags[i] || (v->wheels & (1u<<i)) || wheel->center[2] < 2) continue;
        float arc = wheel->center[1] > 0 ? car->left : car->right;
        float travel = v->distance+fabsf(wheel->center[1])*arc;
        float spin = remainderf(travel/wheel->center[2]*(float)(180/M_PI),360);
        if (DObjSetControlTagAngles(obj,bits,car->tags[i],(vec3_t){spin,0,0})) ++scene.bones;
    }
    if (car->turret) DObjSetControlTagAngles(obj,bits,car->turret,(vec3_t){0,v->turret,0});
    if (car->barrel) DObjSetControlTagAngles(obj,bits,car->barrel,(vec3_t){v->barrel,0,0});
    DObjCalcAnim(obj,bits);
    DObjCalcSkel(obj,bits);
}

int SpVehicleModel(SpMission *mission, const SpPose *pose, const char *name, int draw)
{
    SpWorld *world = mission->world;
    SpVehicleView v;
    if (!SpVehicleViewFor(world,pose->id,&v)) {
        if (!scene.guns && SpGunSound(world,pose->id)) scene.guns = 1;
        return 0;
    }
    if (!scene.bySlot) {
        scene.bySlot = SpAlloc(world->host,world->host->capacity*sizeof(*scene.bySlot));
        if (!scene.bySlot) return -1;
        scene.track = CL_RegisterMaterial("egypt_decal_track_1",7);
    }
    Chassis **slot = scene.bySlot+pose->id.slot;
    if (!*slot) *slot = SpAlloc(world->host,sizeof(**slot));
    Chassis *car = *slot;
    XModel *model = CL_RegisterModel(name);
    if (!model || !car) return -1;
    if (car->id.generation != pose->id.generation || car->model != model)
        BuildRig(world,car,pose,model);
    unsigned tick = world->host->state.tick;
    if (car->tick != tick || !draw) {
        car->previous = car->tick+1 == tick ? car->current : v;
        car->current = v;
        car->tick = tick;
    }
    if (!draw) return 1;
    float t = spDrawTime.fraction;
    if (t < 1 && car->previous.hull == v.hull && car->previous.wreck == v.wreck &&
        (!world->host->pictureCuts || world->host->pictureCuts[pose->id.slot] != tick)) {
        const SpVehicleView *old = &car->previous;
        v.distance = old->distance+t*(v.distance-old->distance);
        v.turret = SpAngleBetween(old->turret,v.turret,t);
        v.barrel = SpAngleBetween(old->barrel,v.barrel,t);
        for (int j = 0; j < 3; ++j)
            v.suspension[j] = old->suspension[j]+t*(v.suspension[j]-old->suspension[j]);
    }
    SpPose body = ChassisPose(pose,&v);
    pose = &body;
    /* The world far plane does not reject dynamic model submissions.
       Apply the mission range before they reserve skin cache space. */
    if (mission->cullDistance > 0) {
        float d2 = 0;
        for (int j = 0; j < 3; ++j) {
            float delta = pose->origin[j]-world->host->state.eye[j];
            d2 += delta*delta;
        }
        if (d2 > mission->cullDistance*mission->cullDistance) return 1;
    }
    GfxEntity e = {.renderFxFlags=0x80};
    memset(e.materialRGBA,255,sizeof(e.materialRGBA));
    memcpy(e.origin,pose->origin,sizeof(e.origin));
    memcpy(e.lighting.origin,e.origin,sizeof(e.origin));
    e.lighting.origin[2] += 24;
    AnglesToAxis(pose->angles,e.axis);
    /* The material samples scene time minus its start time. Freeze the
       tread at rest and run the clock backwards when reversing. */
    if (v.scroll) e.materialTime = (tick-1+t)*(SP_TICK_MS*.001f)-v.distance*v.scroll*.001f;
    if (!v.distance && !v.turret && !v.barrel && !v.burning && !v.speed) {
        if (draw == SP_VEHICLE_TRAILS) return 1;
        e.reType = RT_XMODEL;
        R_AddRefEntityToScene(&e,(GfxModel){.model=model},NULL);
        return 1;
    }
    if (draw == SP_VEHICLE_DRAW) {
        PoseRig(car,pose,&v);
        GfxEntity *skin = R_AddRefEntityToScene(&e,(GfxModel){.obj=&car->object},NULL);
        if (skin) R_SkinGfxEntityDelayed(skin);
    }
    if (spDrawTime.first) {
        /* Sample the completed step. The first picture may be only
           partway to it, which changes both the 14-unit crossing and
           the patch of road that receives the mark. */
        if (t < 1) {
            SpPose end = ChassisPose(&world->host->entities[car->id.slot].pose,&car->current);
            AnglesToAxis(end.angles,e.axis);
            Trails(world,car,&end,&car->current,e.axis);
        } else Trails(world,car,pose,&v,e.axis);
    }
    return 1;
}

static int Sound(const char *name, SpId id, const float *origin, int check, int loop)
{
    if (!name || !*name || !strcmp(name,"-")) return 0;
    const snd_alias_t *alias = Com_PickSoundAlias(name);
    if (!alias || (loop && !(alias->flags & 1))) return 0;
    int playback = SND_PlaySoundAlias(alias,id.slot,origin,0,SASYS_CGAME);
    if (check && playback > 0)
        fprintf(stderr,"Vehicle sound %s playback %d\n",name,playback);
    return playback > 0;
}

static const snd_alias_t *Loop(const char *name)
{
    if (!*name || !strcmp(name,"-")) return NULL;
    const snd_alias_t *alias = Com_PickSoundAlias(name);
    return alias && (alias->flags & 1) ? alias : NULL;
}

int SpCompatibleLoops(const snd_alias_t *a, const snd_alias_t *b)
{
    /* The mixer reports a fatal error for an incompatible blend. */
    return a && b && Com_GetSoundFileName(a) == Com_GetSoundFileName(b) &&
           a->volumeFalloffCurve == b->volumeFalloffCurve && a->flags == b->flags &&
           a->fSlavePercentage == b->fSlavePercentage && a->startDelay == b->startDelay &&
           a->fPitchMin == a->fPitchMax && b->fPitchMin == b->fPitchMax &&
           a->fVolMin == a->fVolMax && b->fVolMin == b->fVolMax &&
           !a->pszSecondaryAliasName && !b->pszSecondaryAliasName;
}

static void Motor(const SpPose *pose, const SpVehicleView *v, int check)
{
    int moving = fabsf(v->speed) > .1f;
    const snd_alias_t *low = Loop(v->sound[moving ? 2 : 0]);
    const snd_alias_t *high = Loop(v->sound[moving ? 3 : 1]);
    float blend = moving ? v->rpm : 1;
    const snd_alias_t *alias = high && (!low || blend >= .5f || !low->fVolMax) ? high : low;
    if (!alias) return;
    if (SpCompatibleLoops(low,high)) {
        SND_PlayBlendedSoundAliases(low,high,blend,pose->id.slot,pose->origin,0,SASYS_CGAME);
        alias = low;
    } else SND_PlaySoundAlias(alias,pose->id.slot,pose->origin,0,SASYS_CGAME);
    /* A loop returns zero milliseconds even when playback succeeds.
       Verify the live spatial channel for this entity instead. */
    if (!check || !moving || scene.engines) return;
    for (int i = 0; i < 45; ++i) {
        const snd_channel_info_t *c = &g_snd.chaninfo[i];
        if (c->entnum != (int)pose->id.slot || c->pAlias0 != alias ||
            c->looptime != g_snd.looptime || c->basevolume <= 0) continue;
        if (i < 32 ? (i >= g_snd.max_3D_channels || SND_Is3DChannelFree(i)) :
            (i >= 32+g_snd.max_stream_channels || SND_IsStreamChannelFree(i))) continue;
        fprintf(stderr,"Vehicle motor %s live channel %d volume %.3f\n",alias->pszAliasName,i,c->basevolume);
        ++scene.engines;
        break;
    }
}

void SpVehicleSounds(SpWorld *world, const SpFrame *frame, int check)
{
    for (unsigned i = 0; i < frame->commands; ++i) {
        const SpCommand *c = frame->events+i;
        if (!strcmp(c->name,"turret_fire"))
            scene.shots += Sound(SpGunSound(world,c->source),c->source,c->point,check,0);
    }
    if (!scene.bySlot) {
        SND_UpdateLoopingSounds();
        return;
    }
    for (unsigned i = 0; i < frame->count; ++i) {
        const SpPose *pose = frame->poses+i;
        Chassis *car = scene.bySlot[pose->id.slot];
        SpVehicleView v;
        if (!car || car->id.generation != pose->id.generation ||
            !SpVehicleViewFor(world,pose->id,&v) || v.wreck) continue;
        if (!v.silent) Motor(pose,&v,check);
        int spinning = fabsf(remainderf(v.turret-car->lastGun,360)) > .1f;
        if (spinning || car->spinning)
            Sound(v.sound[spinning ? 4 : 5],pose->id,pose->origin,check,spinning);
        car->lastGun = v.turret;
        car->spinning = spinning;
    }
    SND_UpdateLoopingSounds();
}

/* Only the silent fixture uses the external camera. The second picture
   uses the player's unmodified sight and the normal fire command. */
int SpVehicleCheck(int check)
{
    scene.check = check && getenv("COD2_CAMPAIGN_VEHICLE_CHECK");
    return scene.check;
}

void SpVehicleControls(SpPlayer *player)
{
    if (!scene.check) return;
    SpWorld *world = player->scene;
    SpEntity *base = SpResolve(world->host,world->vehicle);
    unsigned tick = world->host->state.tick;
    if (!base) return;
    if (!tick) scene.heading = base->pose.angles[1];
    player->input = (SpInput){
        .forward=tick < 127 ? 64 : 0,
        .right=tick >= 36 && tick < 54 ? 38 : 0,
        .buttons=tick == 43 || tick == 183,
        .pitch=2, .yaw=scene.heading+(tick > 73 ? 8 : 0)
    };
}

void SpVehicleCamera(SpWorld *world, refdef_t *camera)
{
    if (!scene.check || world->host->state.tick >= 128) return;
    SpEntity *base = SpResolve(world->host,world->vehicle);
    if (!base) return;
    float angles[3] = {15,base->pose.angles[1]+49,0};
    AnglesToAxis(angles,camera->viewaxis);
    for (int j = 0; j < 3; ++j)
        camera->vieworg[j] = base->pose.origin[j]-camera->viewaxis[0][j]*352;
    camera->vieworg[2] += 38;
}

int SpVehicleProof(SpWorld *world)
{
    if (!scene.check) return 1;
    SpVehicleView v;
    if (!SpVehicleViewFor(world,world->vehicle,&v)) return 0;
    fprintf(stderr,"Vehicle check: models %u wheel updates %u tracks %u puffs %u engines %u shots %u travel %.2f\n",
            scene.models,scene.bones,scene.marks,scene.particles,scene.engines,scene.shots,v.distance);
    return scene.models && scene.bones && scene.marks && scene.particles &&
           scene.engines && scene.shots >= 2 && v.distance > 50;
}
