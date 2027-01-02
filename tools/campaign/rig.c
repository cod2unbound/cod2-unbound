#include "picture.h"
#include "probe.h"
#include "rig.h"
#include "actor_vm.h"
#include "vehicle_view.h"
#include "collision.h"

extern XAnim *XAnimCreateAnims(const char *, int, Alloc_t);
extern void XAnimBlend(XAnim *, unsigned, const char *, unsigned, unsigned, unsigned);
extern XAnimParts *XAnimPrecache(const char *, Alloc_t);
extern void XAnimCreate(XAnim *, unsigned, const char *);
extern XAnimTree *XAnimCreateTree(XAnim *, Alloc_t);
extern void *Hunk_AllocXAnimPrecache(int), *Hunk_AllocXAnimClient(int);
extern int XAnimSetGoalWeight(XAnimTree *, unsigned, float, float, float, unsigned, unsigned, int);
extern void XAnimSetTime(XAnimTree *,unsigned,float);
extern void XAnimClearTreeGoalWeights(XAnimTree *, unsigned, float);
extern struct XModel *CL_RegisterModel(const char *);
extern void Com_ClientDObjCreate(DObjModel_s *, int, XAnimTree *, int);
extern DObj *Com_GetClientDObj(int, int);
extern void DObjUpdateClientInfo(DObj *, float);
extern int CL_DObjCreateSkelForBones(const DObj *, int *, int);
extern void DObjCalcAnim(const DObj *, int *), DObjCalcSkel(const DObj *, int *);
extern void AnglesToAxis(const float *, vec3_t *);
extern GfxEntity *R_AddRefEntityToScene(const GfxEntity *, GfxModel, const centity_t *);
extern void R_SkinGfxEntityDelayed(GfxEntity *);

const char *SpAnimationNote(const char *clip, unsigned index, float *fraction)
{
    extern const char *SL_ConvertToString(unsigned);
    XAnimParts *parts = XAnimPrecache(clip,Hunk_AllocXAnimPrecache);
    if (!parts || index >= parts->notifyCount) return NULL;
    *fraction = parts->notify[index].time;
    return SL_ConvertToString(parts->notify[index].name);
}

void SpRigPlay(SpRig *rig, int clip, float rate, float blend)
{
    XAnimClearTreeGoalWeights(rig->tree, 0, blend);
    XAnimSetGoalWeight(rig->tree, 0, 1, 0, 1, 0, 1, 0);
    XAnimSetGoalWeight(rig->tree, clip, 1, blend, rate, 0, 1, 1);
}

/* Hunk allocations live for the entire mission. Reuse an actor's cleared
   tree when it alternates between the same aim, fire and movement clips.
   Concurrent actors still need independent weights and model bindings. */
typedef struct RigClips {
    const char *body, *face;
    XAnim *anims;
    XAnimTree *tree;
    struct RigClips *next;
} RigClips;
static RigClips *actorClips[1024];

int SpRigCreate(SpRig *rig, int handle, const char **models, const char **tags, int count,
                const char **clips, int n)
{
    DObjModel_s parts[5] = {0};
    if (count < 1 || count > 5 || n < 0 || n > 254)
        return 0;
    for (int i = 0; i < count; ++i) {
        parts[i].model = CL_RegisterModel(models[i]);
        parts[i].boneName = tags ? tags[i] : NULL;
        if (!parts[i].model)
            return 0;
    }
    RigClips **list = (unsigned)handle < 1024 && (n == 1 || n == 2) ? &actorClips[handle] : NULL;
    const char *face = n == 2 ? clips[1] : NULL;
    for (RigClips *set = list ? *list : NULL; set; set = set->next) {
        if (strcmp(set->body,clips[0]) || (set->face != face &&
            (!face || !set->face || strcmp(set->face,face)))) continue;
        rig->anims = set->anims;
        rig->tree = set->tree;
        break;
    }
    if (n && !rig->tree) {
        rig->anims = XAnimCreateAnims("campaign", n+1, Hunk_AllocXAnimClient);
        XAnimBlend(rig->anims, 0, "root", 1, n, 0);
        for (int i = 0; i < n; ++i) {
            const char *name = clips[i] && *clips[i] ? clips[i] : clips[0];
            if (!name || !*name || !XAnimPrecache(name, Hunk_AllocXAnimPrecache))
                return 0;
            XAnimCreate(rig->anims, i+1, name);
        }
        rig->tree = XAnimCreateTree(rig->anims, Hunk_AllocXAnimClient);
        if (list) {
            RigClips *set = Hunk_AllocXAnimClient(sizeof(*set));
            *set = (RigClips){clips[0],face,rig->anims,rig->tree,*list};
            *list = set;
        }
    }
    if (n) SpRigPlay(rig, 1, 1, 0);
    Com_ClientDObjCreate(parts, count, rig->tree, handle);
    rig->object = Com_GetClientDObj(handle, 0);
    return rig->object != NULL;
}

static float RootOffset(const XAnim *anims, float time, const vec3_t *base, float *origin)
{
    extern void XAnimGetAbsDelta(const XAnim *,unsigned,float *,float *,float);
    float turn[2], offset[3];
    XAnimGetAbsDelta(anims,1,turn,offset,time);
    for (int i = 0; i < 3; ++i)
        for (int j = 0; j < 3; ++j) origin[i] += base[j][i]*offset[j];
    return atan2f(turn[0],turn[1])*360/(float)M_PI;
}

static void Transform(SpRig *rig, GfxEntity *out, const float *angles, int rootMotion)
{
    GfxEntity entity = *out;
    AnglesToAxis(angles, entity.axis);
    if (rootMotion && rig->tree) {
        extern float XAnimGetTime(const XAnimTree *,unsigned);
        extern void MatrixMultiply(const float (*)[3],const float (*)[3],float (*)[3]);
        float yaw[3] = {0};
        vec3_t axis[3], base[3];
        yaw[1] = RootOffset(rig->anims,XAnimGetTime(rig->tree,1),entity.axis,entity.origin);
        AnglesToAxis(yaw,axis);
        memcpy(base,entity.axis,sizeof(base));
        MatrixMultiply(axis,base,entity.axis);
        memcpy(entity.lighting.origin,entity.origin,sizeof(entity.origin));
        entity.lighting.origin[2] += 24;
    }
    *out = entity;
}

static float ClipTime(const SpTrack *track, unsigned tick)
{
    if (!track->duration) return 1; /* Hold the final death pose. */
    unsigned elapsed = track->rate ? tick-track->began : track->began;
    float time = (float)elapsed/track->duration;
    return track->loop ? time-floorf(time) : fminf(1,time);
}

/* Never feed fractional animation times into the collision sampler. */
static float DrawClipTime(const SpTrack *track, unsigned tick)
{
    if (spDrawTime.fraction >= 1 || !track->duration || !track->rate || tick <= track->began)
        return ClipTime(track,tick);
    float elapsed = (tick-track->began-1)+spDrawTime.fraction;
    float time = elapsed/track->duration;
    return track->loop ? time-floorf(time) : fminf(1,time);
}

static int DrawRigAtTick(SpRig *rig, const float *origin, const float *angles, int firstPerson, int rootMotion,
                const SpCastMember *actor, unsigned tick, float windowTime, int equipmentLayer)
{
    if (!rig->object)
        return 0;
    int bits[4] = {-1,-1,-1,-1};
    if (rig->tree)
        DObjUpdateClientInfo(rig->object, spDrawTime.elapsed * .001f);
    if (rig->tree && actor && actor->motion.animation)
        XAnimSetTime(rig->tree,1,DrawClipTime(&actor->motion,tick));
    else if (rig->tree && windowTime >= 0)
        XAnimSetTime(rig->tree,1,windowTime);
    if (rig->tree && equipmentLayer)
        XAnimSetTime(rig->tree,equipmentLayer,DrawClipTime(&actor->equipment,tick));
    if (!CL_DObjCreateSkelForBones(rig->object, bits, 0)) {
        DObjCalcAnim(rig->object, bits);
        DObjCalcSkel(rig->object, bits);
    }
    GfxEntity entity = {.renderFxFlags = firstPerson ? 0x8c : 0x80};
    memset(entity.materialRGBA, 255, sizeof(entity.materialRGBA));
    memcpy(entity.origin, origin, sizeof(entity.origin));
    memcpy(entity.lighting.origin, origin, sizeof(entity.lighting.origin));
    if (!firstPerson)
        entity.lighting.origin[2] += 24;
    Transform(rig,&entity,angles,rootMotion);
    GfxEntity *skin = R_AddRefEntityToScene(&entity, (GfxModel){.obj = rig->object}, NULL);
    if (skin)
        R_SkinGfxEntityDelayed(skin);
    return skin != NULL;
}

int SpRigDraw(SpRig *rig, const float *origin, const float *angles, int firstPerson, int rootMotion)
{
    return DrawRigAtTick(rig,origin,angles,firstPerson,rootMotion,NULL,0,-1,0);
}

#include "live.h"
extern void Com_SafeClientDObjFree(int), XAnimClearTree(XAnimTree *);

typedef struct {
    SpRig rig;
    SpId id;
    const char *models[5], *clip, *face, *equipment, *tag, *propTag, *straight, *down;
    unsigned began, faceBegan;
    float previous[3], direction;
    int walking;
} ActorView;

/* Client handles 1024..1151 are reserved for the player's weapons. */
static ActorView cast[1024];

static ActorView *FindActor(SpMission *mission, SpId id)
{
    ActorView *empty = NULL;
    for (unsigned i = 0; i < 1024; ++i) {
        ActorView *view = &cast[i];
        if (view->id.slot == id.slot && view->id.generation == id.generation)
            return view;
        if (!empty && !SpResolve(mission->world->host,view->id))
            empty = view;
    }
    return empty;
}

static int Human(SpMission *mission, const SpCastMember *a)
{
    /* Some winter uniforms include the face and helmet in one model. */
    const char *name = SpRead(mission->world->records+a->id.slot,"classname");
    return a->head || (name && !strncmp(name,"actor_",6));
}

/* Draw and trace the same base pose while the next shot is pending. */
static const char *BasePose(const SpCastMember *a, int posture)
{
    if (posture == NAV_MOUNT) return "ladder_climbon";
    if (posture == NAV_DESCEND) return "ladder_climbdown";
    if (posture == NAV_HIGH_DROP) return "jump_down_96";
    if (posture == NAV_CROUCH_JUMP) return "jump_across_72";
    if (posture == NAV_STEP_DOWN) return "step_down_low_wall";
    if (posture == NAV_STEP_UP) return "step_up_low_wall";
    if (!a->weapon) return "standunarmed_idle_loop";
    if (posture == NAV_PRONE) return "prone_aim_idle";
    if (SpActorAiming(a->id))
        return posture == NAV_CROUCH ? "crouch_aim_straight" : "stand_aim_straight";
    return posture == NAV_CROUCH ? "crouch_alert_a_idle" : "patrolstand_idle";
}

static void Settle(SpMission *mission, SpPose *pose, const SpCastMember *a, int posture, SpEntity *e)
{
    SpPose p = *pose;
    /* Path nodes can be above ground. Settle the visual root on a
       walkable surface without shifting attached riders or jumps. */
    if (posture != NAV_AIR && posture != NAV_CLIMB && posture != NAV_WINDOW && posture != NAV_DROP &&
        posture != NAV_MOUNT && posture != NAV_DESCEND && posture != NAV_HIGH_DROP &&
        posture != NAV_STEP_DOWN && posture != NAV_STEP_UP && posture != NAV_CROUCH_JUMP &&
        Human(mission,a) && !e->parent.generation && (!a->scripted || fabsf(a->finish[2]) < 8)) {
        vec3_t to, mins = {-4,-4,0}, maxs = {4,4,8};
        memcpy(to,p.origin,sizeof(to));
        to[2] -= NAV_MARK_DROP;
        trace_t hit;
        SpTrace(mission->world,&hit,p.origin,to,mins,maxs,a->id.slot ? NAV_SOLDIER_MASK : NAV_PLAYER_MASK);
        if (!hit.startsolid && hit.fraction < 1 && hit.normal[2] > .65f)
            p.origin[2] -= hit.fraction*NAV_MARK_DROP;
    }
    *pose = p;
}

/* Evaluate collision at simulation time, even on a replay with no renderer.
   Only clip definitions are cached. The skeleton and model bindings belong
   to this trace and never borrow a previous frame's skinning buffers. */
static SpMission *level;

static int CollisionClip(SpRig *rig, const char *clip)
{
    typedef struct Entry { const char *clip; XAnim *anims; XAnimTree *tree; struct Entry *next; } Entry;
    static Entry *cache;
    Entry *entry = cache;
    while (entry && strcmp(entry->clip,clip)) entry = entry->next;
    if (!entry) {
        if (!XAnimPrecache(clip,Hunk_AllocXAnimPrecache)) return 0;
        entry = Hunk_AllocXAnimClient(sizeof(*entry));
        entry->clip = clip;
        entry->anims = XAnimCreateAnims("collision",2,Hunk_AllocXAnimClient);
        XAnimBlend(entry->anims,0,"root",1,1,0);
        XAnimCreate(entry->anims,1,clip);
        entry->tree = XAnimCreateTree(entry->anims,Hunk_AllocXAnimClient);
        entry->next = cache;
        cache = entry;
    }
    rig->anims = entry->anims;
    rig->tree = entry->tree;
    return 1;
}

/* Several crew members can share the same turret attachment. Sample the
   root at this tick, including clips that start and finish in different
   places. The parent transform remains the script and rendering anchor. */
static void ScriptedFeet(const SpPose *pose, const SpCastMember *a, float *feet)
{
    if (!a->scripted || !a->motion.animation) return;
    SpRig rig = {0};
    if (!CollisionClip(&rig,a->motion.animation)) return;
    float time = ClipTime(&a->motion,level->world->host->state.tick);
    vec3_t axis[3];
    AnglesToAxis(pose->angles,axis);
    RootOffset(rig.anims,time,axis,feet);
}

static void SettleActor(SpId id, float *feet)
{
    const SpCastMember *a = level->actors[id.slot];
    if (!a || a->id.generation != id.generation || !a->body) return;
    SpEntity *e = level->world->host->entities+id.slot;
    SpPose pose = e->pose;
    float time;
    Settle(level,&pose,a,SpActorPosture(id,&time),e);
    memcpy(feet,pose.origin,sizeof(pose.origin));
    ScriptedFeet(&pose,a,feet);
}

typedef struct {
    SpRig rig;
    DObj object;
    _Alignas(16) char bones[sizeof(DSkel)+128*sizeof(DObjAnimMat)];
} Sample;

static int SampleRig(Sample *sample, const SpCastMember *a, const char *clip, float windowTime)
{
    extern void DObjCreate(DObjModel_s *,unsigned,XAnimTree *,char *,unsigned);
    extern void DObjCreateSkel(const DObj *,char *,int);
    SpRig *rig = &sample->rig;
    DObj *object = &sample->object;
    if (clip) {
        if (!CollisionClip(rig,clip)) return 0;
        SpRigPlay(rig,1,1,0);
        XAnimSetTime(rig->tree,1,a->motion.animation ? ClipTime(&a->motion,level->world->host->state.tick) : fmaxf(0,windowTime));
    }
    DObjModel_s parts[3] = {0};
    int count = 0;
    const char *names[] = {a->body,a->head,a->hat};
    for (int i = 0; i < 3; ++i)
        if (names[i]) parts[count++].model = CL_RegisterModel(names[i]);
    DObjCreate(parts,count,rig->tree,(char *)object,0);
    rig->object = object;
    DObjCreateSkel(object,sample->bones,1);
    int bits[4] = {-1,-1,-1,-1};
    DObjCalcAnim(object,bits);
    DObjCalcSkel(object,bits);
    return 1;
}

static void ReleaseSample(Sample *sample)
{
    extern void DObjFree(DObj *);
    DObjFree(&sample->object);
    if (sample->rig.tree) XAnimClearTree(sample->rig.tree);
}

/* Read the simulated pose even when the prop is off camera. A rope's
   climb points can be hundreds of units from their bind positions. */
static int PropTag(const SpCastMember *a, const char *tag, vec3_t *out)
{
    extern unsigned SL_FindLowercaseString(const char *);
    extern int DObjGetBoneIndex(const DObj *,unsigned);
    extern DObjAnimMat *DObjGetRotTransArray(const DObj *);
    extern void ConvertQuatToMat(const DObjAnimMat *,vec3_t *);
    const char *kind = SpRead(level->world->records+a->id.slot,"classname");
    if (!kind || (strcmp(kind,"script_model") && strcmp(kind,"script_vehicle"))) return 0;
    Sample sample = {0};
    if (!SampleRig(&sample,a,a->motion.animation,-1)) return 0;
    unsigned name = SL_FindLowercaseString(tag);
    int bone = name ? DObjGetBoneIndex(&sample.object,name) : -1;
    const DObjAnimMat *pose = DObjGetRotTransArray(&sample.object);
    int found = bone >= 0 && pose;
    if (found) {
        ConvertQuatToMat(pose+bone,out);
        memcpy(out[3],pose[bone].trans,sizeof(vec3_t));
    }
    ReleaseSample(&sample);
    return found;
}

static int TracePose(const SpPose *pose, const SpCastMember *a, int rifle,
                     const float *from, const float *to, float *fraction)
{
    extern void DObjTraceline(DObj *,float *,float *,unsigned char *,DObjTrace *);
    extern void *imp_bulletPriorityMap, *imp_riflePriorityMap;
    SpPose p = *pose;
    SpEntity *e = level->world->host->entities+p.id.slot;
    float windowTime;
    int posture = SpActorPosture(p.id,&windowTime);
    Settle(level,&p,a,posture,e);
    vec3_t center;
    memcpy(center,p.origin,sizeof(center));
    ScriptedFeet(&p,a,center);
    float delta[3], length = 0, projection = 0;
    for (int j = 0; j < 3; ++j) {
        delta[j] = to[j]-from[j];
        length += delta[j]*delta[j];
        projection += delta[j]*(center[j]-from[j]);
    }
    float t = length ? fminf(*fraction,fmaxf(0,projection/length)) : 0;
    for (int j = 0; j < 3; ++j)
        if (fabsf(from[j]+delta[j]*t-center[j]) > 112+fabsf(a->finish[j])) return 0;
    const char *clip = a->motion.animation;
    if (!clip && Human(level,a)) clip = posture == NAV_WINDOW ? "windowclimb" :
        posture == NAV_DROP ? "jump_down_56" : BasePose(a,posture);
    Sample sample = {0};
    if (!SampleRig(&sample,a,clip,windowTime)) return 0;
    GfxEntity entity = {0};
    memcpy(entity.origin,p.origin,sizeof(p.origin));
    Transform(&sample.rig,&entity,p.angles,a->motion.animation && a->scripted);
    vec3_t start = {0}, end = {0};
    for (int i = 0; i < 3; i++)
        for (int j = 0; j < 3; j++) {
            start[i] += entity.axis[i][j]*(from[j]-entity.origin[j]);
            end[i] += entity.axis[i][j]*(to[j]-entity.origin[j]);
        }
    DObjTrace hit = {.fraction=*fraction};
    unsigned char priority[256] = {0};
    memcpy(priority,rifle ? imp_riflePriorityMap : imp_bulletPriorityMap,HITLOC_NUM);
    DObjTraceline(&sample.object,start,end,priority,&hit);
    ReleaseSample(&sample);
    if (hit.fraction >= *fraction || !hit.partGroup || hit.partGroup >= HITLOC_NUM) return 0;
    *fraction = hit.fraction;
    return hit.partGroup;
}

void SpRigCollision(SpMission *mission)
{
    level = mission;
    mission->tracePose = TracePose;
    mission->settleActor = SettleActor;
    mission->propTag = PropTag;
}

/* Delayed skinning allocates from a fixed per-frame buffer before the
   renderer rejects off-screen surfaces. Cull a conservative sphere here,
   including the whole root translation of a scripted animation. */
static int InView(const refdef_t *camera, const DObj *object, const SpPose *p, const SpCastMember *a)
{
    extern void DObjGetBounds(const DObj *,float *,float *);
    vec3_t low, high, local = {0};
    DObjGetBounds(object,low,high);
    float radius2 = 0;
    for (int j = 0; j < 3; ++j) {
        float extent = fmaxf(fabsf(low[j]),fabsf(high[j]));
        if (a->scripted) extent += fabsf(a->finish[j]);
        radius2 += extent*extent;
        for (int k = 0; k < 3; ++k)
            local[k] += camera->viewaxis[k][j]*(p->origin[j]-camera->vieworg[j]);
    }
    if (!radius2) return 1;
    float radius = sqrtf(radius2);
    for (int j = 1; j <= 2; ++j) {
        float angle = (j == 1 ? camera->fov_x : camera->fov_y)*(M_PI/360);
        if (fabsf(local[j])*cosf(angle) - local[0]*sinf(angle) > radius) return 0;
    }
    return 1;
}

static int Character(SpMission *mission, const SpPose *pose, const SpCastMember *a, const refdef_t *camera)
{
    ActorView *v = FindActor(mission,pose->id);
    if (!v) return 0;
    int handle = (int)(v-cast);
    const char *parts[5] = {a->body}, *tags[5] = {0};
    int count = 1;
    if (a->head) parts[count++] = a->head;
    if (a->hat) parts[count++] = a->hat;
    if (a->weapon) {
        tags[count] = a->weaponTag;
        parts[count++] = a->weapon;
    }
    if (a->prop) {
        tags[count] = a->propTag;
        parts[count++] = a->prop;
    }
    int same = v->id.generation == a->id.generation && v->id.slot == a->id.slot;
    SpEntity *e = mission->world->host->entities+pose->id.slot;
    /* Classify locomotion from whole steps, not the distance travelled
       since the last picture. A stationary sample must not restart a clip. */
    const float *position = e->pose.origin;
    float dx = position[0]-v->previous[0], dy = position[1]-v->previous[1];
    float distance2 = dx*dx+dy*dy;
    int walking = same && !e->parent.generation && distance2 > .01f && distance2 < 16*16;
    if (!spDrawTime.first && same) walking = v->walking;
    float direction = walking && spDrawTime.first ? atan2f(dy,dx)*(180/(float)M_PI) : v->direction;
    float windowTime;
    int posture = SpActorPosture(pose->id,&windowTime);
    const char *clip = a->motion.animation;
    if (!clip && Human(mission,a)) {
        if (posture == NAV_CLIMB) clip = "ladder_climbup";
        else if (posture == NAV_MOUNT || posture == NAV_DESCEND ||
                 posture == NAV_STEP_DOWN || posture == NAV_STEP_UP ||
                 posture == NAV_CROUCH_JUMP || posture == NAV_HIGH_DROP) clip = BasePose(a,posture);
        else if (posture == NAV_WINDOW) clip = "windowclimb";
        else if (posture == NAV_DROP) clip = "jump_down_56";
        else if (posture == NAV_AIR) clip = "traverse_wallhop";
        else if (posture == NAV_CROUCH && walking) clip = "crouchwalk_loop";
        else if (walking) clip = a->weapon ? "patrolwalk_swagger" : "standunarmed_walk_plain";
        else clip = BasePose(a,posture);
    }
    int aimed = clip && clip == a->motion.animation && a->straight && a->down && a->directions[0];
    const char *face = !aimed && clip && a->lookWeight > 0 ? a->face.animation : NULL;
    int layerCount = aimed ? 3 : face ? 2 : clip ? 1 : 0;
    int equipmentLayer = a->equipment.animation ? layerCount+1 : 0;
    int changed = 0;
    if (!v->rig.object || !same || v->face != face || v->equipment != a->equipment.animation ||
        v->straight != (aimed ? a->straight : NULL) || v->down != (aimed ? a->down : NULL) ||
        v->tag != a->weaponTag || v->propTag != a->propTag || memcmp(v->models,parts,sizeof(parts)) || v->clip != clip) {
        if (v->rig.tree) XAnimClearTree(v->rig.tree);
        if (v->rig.object) Com_SafeClientDObjFree(handle);
        *v = (ActorView){.id = a->id, .clip = clip, .tag = a->weaponTag, .propTag = a->propTag, .began = a->motion.began};
        memcpy(v->models,parts,sizeof(parts));
        fprintf(stderr,"Rig %u %s %s %s %s %s\n",a->id.slot,a->body,a->head ? a->head : "-",
                a->hat ? a->hat : "-",a->weapon ? a->weapon : "-",clip ? clip : "-");
        if (aimed) { v->straight = a->straight; v->down = a->down; }
        const char *layers[4] = {clip,aimed ? v->straight : face,v->down};
        v->equipment = a->equipment.animation;
        if (equipmentLayer) layers[layerCount++] = v->equipment;
        if (!SpRigCreate(&v->rig,handle,parts,tags,count,layers,layerCount)) return 0;
        v->face = face;
        changed = 1;
        if (a->motion.animation && a->motion.rate != 1) SpRigPlay(&v->rig,1,a->motion.rate,0);
    } else if (clip && v->began != a->motion.began) {
        changed = 1;
        v->began = a->motion.began;
        SpRigPlay(&v->rig,1,a->motion.rate,0);
    }
    if (aimed) {
        for (int i = 1; i <= 3; ++i) {
            int look = a->scripted && i > 1;
            XAnimSetGoalWeight(v->rig.tree,i,a->directions[0]*a->directions[i],0,
                               look ? a->face.rate : a->motion.rate,0,1,changed);
            if (look) XAnimSetTime(v->rig.tree,i,DrawClipTime(&a->face,mission->world->host->state.tick));
        }
    }
    if (face && (changed || v->faceBegan != a->face.began)) {
        v->faceBegan = a->face.began;
        XAnimSetGoalWeight(v->rig.tree,2,a->lookWeight,0,a->face.rate,0,1,1);
    }
    if (equipmentLayer && changed)
        XAnimSetGoalWeight(v->rig.tree,equipmentLayer,1,0,a->equipment.rate,0,1,1);
    memcpy(v->previous,position,sizeof(v->previous));
    v->walking = walking;
    v->direction = direction;
    if (camera) {
        SpPose p = *pose;
        if (!a->motion.animation && walking) p.angles[1] = direction;
        Settle(mission,&p,a,posture,e);
        if (!InView(camera,v->rig.object,&p,a)) return 1;
        DrawRigAtTick(&v->rig,p.origin,p.angles,0,a->motion.animation && a->scripted,a,
                      mission->world->host->state.tick,windowTime,equipmentLayer);
    }
    return 1;
}

int SpSceneModel(SpMission *mission, const SpPose *pose, const refdef_t *camera)
{
    int draw = camera != NULL;
    unsigned slot = pose->id.slot;
    SpCastMember *a = mission->actors[slot];
    if (a && a->id.generation == pose->id.generation && a->body && *a->body) {
        /* A vehicle can request an animation rig before its first clip.
           Let the chassis own the parked and rolling poses between clips. */
        SpVehicleView v;
        if (!SpVehicleViewFor(mission->world,pose->id,&v))
            return Character(mission,pose,a,camera);
        if (a->motion.animation) {
            /* The clip supplies the body, but the road still needs
               the chassis contacts for tread marks and dust. */
            if (draw && SpVehicleModel(mission,pose,a->body,SP_VEHICLE_TRAILS) < 0) return 0;
            SpPose body = *pose;
            body.origin[2] += v.suspension[0];
            body.angles[0] += v.suspension[1];
            body.angles[2] += v.suspension[2];
            return Character(mission,&body,a,camera);
        }
    }
    const char *name = SpRead(mission->world->records+slot,"model");
    if (!name || strncasecmp(name,"xmodel/",7)) return 1;
    int vehicle = SpVehicleModel(mission,pose,name,draw ? SP_VEHICLE_DRAW : SP_VEHICLE_PREPARE);
    if (vehicle) return vehicle > 0;
    struct XModel *model = CL_RegisterModel(name);
    if (!draw || !model) return 1;
    GfxEntity entity = {.reType = (refEntityType_t)1, .renderFxFlags = 0x80};
    memset(entity.materialRGBA,255,sizeof(entity.materialRGBA));
    memcpy(entity.origin,pose->origin,sizeof(entity.origin));
    memcpy(entity.lighting.origin,pose->origin,sizeof(entity.origin));
    AnglesToAxis(pose->angles,entity.axis);
    R_AddRefEntityToScene(&entity,(GfxModel){.model = model},NULL);
    return 1;
}
