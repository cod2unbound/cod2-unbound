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
    if (n) {
        rig->anims = XAnimCreateAnims("campaign", n+1, Hunk_AllocXAnimClient);
        XAnimBlend(rig->anims, 0, "root", 1, n, 0);
        for (int i = 0; i < n; ++i) {
            const char *name = clips[i] && *clips[i] ? clips[i] : clips[0];
            if (!name || !*name || !XAnimPrecache(name, Hunk_AllocXAnimPrecache))
                return 0;
            XAnimCreate(rig->anims, i+1, name);
        }
        rig->tree = XAnimCreateTree(rig->anims, Hunk_AllocXAnimClient);
        SpRigPlay(rig, 1, 1, 0);
    }
    Com_ClientDObjCreate(parts, count, rig->tree, handle);
    rig->object = Com_GetClientDObj(handle, 0);
    return rig->object != NULL;
}

int SpRigDraw(SpRig *rig, const float *origin, const float *angles, int firstPerson, int rootMotion)
{
    if (!rig->object)
        return 0;
    int bits[4] = {-1,-1,-1,-1};
    if (rig->tree)
        DObjUpdateClientInfo(rig->object, SP_TICK_MS * .001f);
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
    AnglesToAxis(angles, entity.axis);
    if (rootMotion && rig->tree) {
        extern float XAnimGetTime(const XAnimTree *,unsigned);
        extern void XAnimGetAbsDelta(const XAnim *,unsigned,float *,float *,float);
        extern void MatrixMultiply(const float (*)[3],const float (*)[3],float (*)[3]);
        float turn[2], offset[3], yaw[3] = {0};
        vec3_t axis[3], base[3];
        XAnimGetAbsDelta(rig->anims,1,turn,offset,XAnimGetTime(rig->tree,1));
        yaw[1] = atan2f(turn[0],turn[1])*360/(float)M_PI;
        AnglesToAxis(yaw,axis);
        memcpy(base,entity.axis,sizeof(base));
        MatrixMultiply(axis,base,entity.axis);
        for (int i = 0; i < 3; ++i)
            for (int j = 0; j < 3; ++j) entity.origin[i] += base[j][i]*offset[j];
        memcpy(entity.lighting.origin,entity.origin,sizeof(entity.origin));
        entity.lighting.origin[2] += 24;
    }
    GfxEntity *skin = R_AddRefEntityToScene(&entity, (GfxModel){.obj = rig->object}, NULL);
    if (skin)
        R_SkinGfxEntityDelayed(skin);
    return skin != NULL;
}

#include "live.h"
extern void Com_SafeClientDObjFree(int), XAnimClearTree(XAnimTree *);

typedef struct {
    SpRig rig;
    SpId id;
    const char *models[5], *clip, *face, *tag, *propTag, *straight, *down;
    unsigned began, faceBegan;
    float previous[3], direction;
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

static int Character(SpMission *mission, const SpPose *pose, const SpCastMember *a, int draw)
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
    float dx = pose->origin[0]-v->previous[0], dy = pose->origin[1]-v->previous[1];
    float distance2 = dx*dx+dy*dy;
    int walking = same && !e->parent.generation && distance2 > .01f && distance2 < 16*16;
    float direction = walking ? atan2f(dy,dx)*(180/(float)M_PI) : v->direction;
    int posture = SpActorPosture(pose->id);
    const char *clip = a->motion.animation;
    if (!clip && a->head) {
        if (posture == NAV_CLIMB) clip = "ladder_climbup";
        else if (posture == NAV_AIR) clip = "traverse_wallhop";
        else if (posture == NAV_CROUCH && walking) clip = "crouchwalk_loop";
        else if (a->weapon) clip = walking ? "patrolwalk_swagger" : "patrolstand_idle";
        else clip = walking ? "standunarmed_walk_plain" : "standunarmed_idle_loop";
    }
    int aimed = clip && clip == a->motion.animation && a->straight && a->down && a->directions[0];
    const char *face = !aimed && clip && a->lookWeight > 0 ? a->face.animation : NULL;
    int changed = 0;
    if (!v->rig.object || !same || v->face != face ||
        v->straight != (aimed ? a->straight : NULL) || v->down != (aimed ? a->down : NULL) ||
        v->tag != a->weaponTag || v->propTag != a->propTag || memcmp(v->models,parts,sizeof(parts)) || v->clip != clip) {
        if (v->rig.tree) XAnimClearTree(v->rig.tree);
        if (v->rig.object) Com_SafeClientDObjFree(handle);
        *v = (ActorView){.id = a->id, .clip = clip, .tag = a->weaponTag, .propTag = a->propTag, .began = a->motion.began};
        memcpy(v->models,parts,sizeof(parts));
        fprintf(stderr,"Rig %u %s %s %s %s %s\n",a->id.slot,a->body,a->head ? a->head : "-",
                a->hat ? a->hat : "-",a->weapon ? a->weapon : "-",clip ? clip : "-");
        if (aimed) { v->straight = a->straight; v->down = a->down; }
        const char *layers[] = {clip,aimed ? v->straight : face,v->down};
        if (!SpRigCreate(&v->rig,handle,parts,tags,count,layers,aimed ? 3 : face ? 2 : clip ? 1 : 0)) return 0;
        v->face = face;
        changed = 1;
        if (a->motion.animation && a->motion.rate != 1) SpRigPlay(&v->rig,1,a->motion.rate,0);
    } else if (clip && v->began != a->motion.began) {
        changed = 1;
        v->began = a->motion.began;
        SpRigPlay(&v->rig,1,a->motion.rate,0);
    }
    if (aimed) {
        for (int i = 1; i <= 3; ++i)
            XAnimSetGoalWeight(v->rig.tree,i,a->directions[0]*a->directions[i],0,a->motion.rate,0,1,changed);
    }
    if (face && (changed || v->faceBegan != a->face.began)) {
        v->faceBegan = a->face.began;
        XAnimSetGoalWeight(v->rig.tree,2,a->lookWeight,0,a->face.rate,0,1,1);
    }
    memcpy(v->previous,pose->origin,sizeof(v->previous));
    v->direction = direction;
    if (draw) {
        SpPose p = *pose;
        if (!a->motion.animation && walking) p.angles[1] = direction;
        /* Path nodes can be above ground. Settle the visual root on a
           walkable surface without shifting attached riders or jumps. */
        if (posture != NAV_AIR && posture != NAV_CLIMB && a->head && !e->parent.generation && (!a->scripted || fabsf(a->finish[2]) < 8)) {
            vec3_t to, mins = {-4,-4,0}, maxs = {4,4,8};
            memcpy(to,p.origin,sizeof(to));
            to[2] -= 72;
            trace_t hit;
            SpTrace(mission->world,&hit,p.origin,to,mins,maxs,0x02810011);
            if (!hit.startsolid && hit.fraction < 1 && hit.normal[2] > .65f)
                p.origin[2] -= hit.fraction*72;
        }
        SpRigDraw(&v->rig,p.origin,p.angles,0,a->motion.animation && a->scripted);
    }
    return 1;
}

int SpSceneModel(SpMission *mission, const SpPose *pose, int draw)
{
    unsigned slot = pose->id.slot;
    SpCastMember *a = mission->actors[slot];
    if (a && a->id.generation == pose->id.generation && a->body && *a->body) {
        /* A vehicle can request an animation rig before its first clip.
           Let the chassis own the parked and rolling poses between clips. */
        SpVehicleView v;
        if (!SpVehicleViewFor(mission->world,pose->id,&v))
            return Character(mission,pose,a,draw);
        if (a->motion.animation) {
            SpPose body = *pose;
            body.origin[2] += v.suspension[0];
            body.angles[0] += v.suspension[1];
            body.angles[2] += v.suspension[2];
            return Character(mission,&body,a,draw);
        }
    }
    const char *name = SpRead(mission->world->records+slot,"model");
    if (!name || strncasecmp(name,"xmodel/",7)) return 1;
    int vehicle = SpVehicleModel(mission,pose,name,draw);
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
