#include "picture.h"
/* Campaign inventory is indexed by stable catalogue name. Engine weapon
   indices are allocated lazily and never persisted. */
#include "probe.h"
#include "arms.h"
#include "actor_vm.h"
#include "collision.h"
#include "calls_flight.h"
#include "rig.h"
#include "vehicle_view.h"
#include "PC/cgame_mp/cg_local.h"

extern void BG_ClearWeaponDef(void);
extern WeaponDef *BG_LoadWeaponDefInternal(const char *, const char *), *BG_GetWeaponDef(int);
extern int BG_SetupWeaponDef(WeaponDef *, void (*)(int)), BG_GetViewmodelWeaponIndex(const playerState_t *);
extern weaponInfo_t cg_weaponsArray[];
extern void CG_WeaponRunXModelAnims(playerState_t *, weaponInfo_t *);
extern void AngleVectors(const float *, float *, float *, float *);
extern void CG_ImpactMark(MaterialHandle, const float *, const float *, float, const float *, float);
extern MaterialHandle CL_RegisterMaterial(const char *, int);
extern MaterialHandle CL_RegisterMaterialNoMip(const char *, int);
extern void CG_DrawFrameOverlay(float, float, float, float, const float *, MaterialHandle);
extern refexport_t re;
extern snd_alias_t *Com_PickSoundAlias(const char *);
extern int SND_PlaySoundAlias(const snd_alias_t *, int, const float *, int, snd_alias_system_t);
extern int XAnimGetLengthMsec(const XAnim *, unsigned);
extern GfxEntity *R_AddRefEntityToScene(const GfxEntity *, GfxModel, const centity_t *);
extern struct XModel *CL_RegisterModel(const char *);
extern void AnglesToAxis(const float *, vec3_t *);

typedef SpProjectile Projectile;
const SpField spProjectileFields[] = {
    SP_FIELD(Projectile, id, "slot+generation"), SP_FIELD(Projectile, owner, "slot+generation"),
    SP_FIELD(Projectile, index, "weapon-id"), SP_FIELD(Projectile, until, "u32"),
    SP_FIELD(Projectile, origin, "vec3"), SP_FIELD(Projectile, velocity, "vec3"), {0}
};
static struct {
    SpMission *mission;
    SpInventory *inv;
    int engine[SP_WEAPONS], catalogue[SP_WEAPONS];
    SpRig guns[SP_WEAPONS];
    WeaponDef *definitions[SP_WEAPONS];
    struct XModel *models[SP_WEAPONS];
    Projectile grenades[SP_PROJECTILES], burstsThisTick[SP_PROJECTILES];
    unsigned pending, effects, fxCursor, loopTime;
    Projectile queued[SP_COMMANDS];
    unsigned queuedCount;
    int previousWeapon;
    float previousZoom;
    int effectEnd;
    FxImpactTable *impacts;
    MaterialHandle hole;
    playerState_t frame;
    unsigned shots, marks, throws, bursts, aimed, reloaded;
} arms;

/* World guns need ballistic data without allocating a first-person rig. */
static const WeaponDef *Definition(int index)
{
    if (index <= 0 || index > arms.inv->count) return NULL;
    if (arms.engine[index]) return BG_GetWeaponDef(arms.engine[index]);
    if (!arms.definitions[index])
        arms.definitions[index] = BG_LoadWeaponDefInternal("sp",arms.inv->items[index].name);
    return arms.definitions[index];
}

/* Mirror PM_Weapon_AllowReload for a nonempty clip. The silent driver
   must keep moving when a reload button press would have no effect. */
int SpArmsCanTopUp(int index)
{
    const WeaponDef *def = Definition(index);
    if (!def) return 0;
    int space = def->iClipSize - arms.inv->items[index].clip;
    return space > 0 && (!def->bNoPartialReload ||
        (def->iReloadAmmoAdd > 0 && def->iReloadAmmoAdd <= space));
}

static int Load(int index)
{
    if (!index || arms.engine[index])
        return 1;
    SpWeapon *item = arms.inv->items + index;
    WeaponDef *def = BG_LoadWeaponDefInternal("sp", item->name);
    if (!def || *def->szAltWeaponName || def->iClipSize != item->capacity) {
        fprintf(stderr, "Campaign weapon unavailable: %s\n", item->name);
        return 0;
    }
    int id = BG_SetupWeaponDef(def, NULL);
    if (id <= 0 || id >= SP_WEAPONS)
        return 0;
    arms.engine[index] = id;
    arms.catalogue[id] = index;
    if (*def->szWorldModel)
        arms.models[index] = CL_RegisterModel(def->szWorldModel);
    fprintf(stderr, "Weapon %s index %d clip %d\n", item->name, id, def->iClipSize);
    if (!*def->szGunXModel || !*def->szXAnims[1])
        return 1;
    char hands[128], gun[128];
    snprintf(hands, sizeof(hands), "xmodel/%s", def->szHandXModel);
    snprintf(gun, sizeof(gun), "xmodel/%s", def->szGunXModel);
    const char *models[] = {arms.mission->hands && item->kind == SP_PRIMARY ? arms.mission->hands : hands, gun};
    const char *tags[] = {NULL, "tag_weapon"};
    const char *clips[22];
    for (int i = 0; i < 22; ++i)
        clips[i] = def->szXAnims[i+1];
    SpRig *rig = &arms.guns[id];
    if (!SpRigCreate(rig, 1024+id, models, tags, 2, clips, 22))
        return 0;
    weaponInfo_t *info = &cg_weaponsArray[id];
    info->hADSOverlay = def->szOverlayMaterial && *def->szOverlayMaterial ?
        CL_RegisterMaterialNoMip(def->szOverlayMaterial,7) : NULL;
    info->viewModelDObj = rig->object;
    info->tree = rig->tree;
    info->iPrevAnim = -1;
    int durations[23] = {[4]=def->iHoldFireTime, [7]=def->iMeleeTime, [8]=def->iReloadTime,
        [9]=def->iReloadEmptyTime, [10]=def->iReloadStartTime, [11]=def->iReloadEndTime,
        [12]=def->iRaiseTime, [13]=def->iDropTime, [16]=def->quickRaiseTime, [17]=def->quickDropTime};
    for (unsigned i = 0; i < 23; i++)
        info->viewModelAnimRates[i] = durations[i] ? (float)XAnimGetLengthMsec(rig->anims, i)/durations[i] : 1;
    return 1;
}

static int PickupIndex(SpWorld *world, unsigned slot)
{
    const char *name = SpPickupName(world,world->host->entities[slot].pose.id);
    return name ? SpWeaponIndex(arms.inv,name) : 0;
}

/* A scripted throw specifies two world points. Choose a flight time in
   whole simulation steps and account for the gravity step before motion. */
static int ThrowTo(int index, const float *from, const float *to, float fuse)
{
    if (!Load(index)) return 0;
    WeaponDef *def = BG_GetWeaponDef(arms.engine[index]);
    SpPlayer *p = arms.mission->world->host->context;
    return CallsLaunch(arms.mission,index,from,to,fuse,def->iProjectileSpeed,
                       def->iFuseTime*.001f,p->ps.gravity);
}

static int ThrowProfile(int index, float *speed, float *fuse, int *gravity)
{
    if (!Load(index)) return 0;
    WeaponDef *def = BG_GetWeaponDef(arms.engine[index]);
    *speed = def->iProjectileSpeed;
    *fuse = def->iFuseTime*.001f;
    *gravity = ((SpPlayer *)arms.mission->world->host->context)->ps.gravity;
    return 1;
}

int SpArmsInit(SpMission *mission)
{
    arms.mission = mission;
    arms.loopTime = 0;
    SpRigCollision(mission);
    mission->definition = Definition;
    mission->line = SpLine;
    mission->projectiles = arms.grenades;
    mission->throwTo = ThrowTo;
    mission->throwProfile = ThrowProfile;
    mission->projectileContact = SpContactProjectile;
    mission->grenadeSweep = SpGrenadeSweep;
    arms.inv = &mission->inventory;
    BG_ClearWeaponDef();
    arms.hole = CL_RegisterMaterial("decal_bullethole1", 7);
    SpWorld *world = mission->world;
    for (int i = 1; i <= arms.inv->count; ++i)
        if (arms.inv->items[i].owned && !Load(i))
            return 0;
    for (unsigned i = 1; i < world->host->count; ++i) {
        int index = PickupIndex(world, i);
        if (!index)
            continue;
        const char *model = SpRead(&world->records[i], "model");
        if (model && !arms.models[index])
            arms.models[index] = CL_RegisterModel(model);
    }
    return 1;
}

void SpChooseWeapon(int slot)
{
    SpInventory *inv = arms.inv;
    if (slot < 0)
        slot = inv->selected == inv->slots[0];
    if (!inv->frozen && !inv->disabled && inv->slots[slot])
        inv->selected = inv->slots[slot];
}

static int Pickup(SpPlayer *p)
{
    SpHost *h = p->scene->host;
    float nearest = 80;
    int best = 0, index = 0;
    for (unsigned i = 1; i < h->count; i++) {
        SpEntity *e = &h->entities[i];
        int n = PickupIndex(p->scene, i);
        if (!n) continue;
        SpWeapon *item = arms.inv->items+n;
        if (item->owned && ((item->kind != SP_FRAG && item->kind != SP_SMOKE) ||
                            item->clip >= item->capacity || !item->initial))
            continue;
        const float *o = e->pose.origin, *eye = h->state.eye;
        float d = hypotf(hypotf(o[0]-eye[0], o[1]-eye[1]), o[2]-eye[2]);
        if (d >= nearest)
            continue;
        /* A loose gun we just put down should not steal another use
           while we are still looking at the weapon rack. */
        if (!e->parent.generation && SpRead(p->scene->records+i,"pickupammo")) {
            vec3_t forward;
            AngleVectors(h->state.viewAngles,forward,NULL,NULL);
            float dot = 0;
            for (int j = 0; j < 3; ++j) dot += forward[j]*(o[j]-eye[j]);
            if (dot <= 0 || 2*dot*dot < d*d) continue;
        }
        vec3_t point = {0};
        trace_t hit;
        SpTrace(p->scene, &hit, eye, o, point, point, 0x2806831);
        if (hit.fraction < .95f)
            continue;
        nearest = d;
        best = i;
        index = n;
    }
    if (!index)
        return 1;
    if (!Load(index))
        return 0;
    SpInventory *inv = arms.inv;
    SpId pickup = h->entities[best].pose.id;
    SpWeapon *item = inv->items+index;
    if (item->kind == SP_PRIMARY) {
        const WeaponDef *def = Definition(index);
        int fixed = def->iDropAmmoMin == def->iDropAmmoMax ? def->iDropAmmoMin : 0;
        if (!SpMissionTakePrimary(pickup,fixed)) return 0;
    } else if (item->owned) {
        item->clip += item->initial;
        if (item->clip > item->capacity) item->clip = item->capacity;
    } else if (!SpGive(inv, index)) {
        return 0;
    }
    fprintf(stderr, "Pickup %s tick %u\n", inv->items[index].name, h->state.tick);
    if (item->kind != SP_PRIMARY && !SpTakePickup(p->scene,pickup)) return 0;
    if ((item->kind == SP_FRAG || item->kind == SP_SMOKE) && !SpEmit(h,pickup,"item_taken"))
        return 0;
    return SpEmit(h, h->entities[0].pose.id, "weapon_taken");
}

int SpArmsInput(SpPlayer *p)
{
    SpInventory *inv = arms.inv;
    playerState_t *ps = &p->ps;
    inv->buttons = p->input.buttons;
    inv->use = p->input.use;
    if (inv->frozen) {
        p->input.forward = p->input.right = p->input.buttons = p->input.use = 0;
        p->input.yaw = ps->viewangles[1];
        p->input.pitch = ps->viewangles[0];
    }
    if (inv->disabled)
        p->input.buttons &= 0x700;
    if (p->input.buttons & 0x4000) {
        int index = SpWeaponIndex(inv,"binoculars");
        if (!index || !inv->items[index].owned) p->input.buttons &= ~0x4000;
    }
    /* A rifle attack cancels binoculars. Use their action button while
       raised so movement emits the normal press and release events. */
    if (SpUsingBinoculars(ps->weaponstate) && (p->input.buttons & 1))
        p->input.buttons = (p->input.buttons & ~1) | 0x20;
    /* One press acts on the displayed prompt. Do not also swap the
       equipped weapon for a drop at the player's feet. */
    if (p->input.use && !p->scene->using && !inv->disabled && !SpUseHint(p->scene) && !Pickup(p))
        return 0;
    memset(ps->weapons, 0, sizeof(ps->weapons));
    for (int i = 1; i <= inv->count; ++i) {
        SpWeapon *w = &inv->items[i];
        if (!w->owned)
            continue;
        if (!Load(i))
            return 0;
        int id = arms.engine[i];
        WeaponDef *def = BG_GetWeaponDef(id);
        ps->weapons[id >> 5] |= 1u << (id & 31);
        ps->ammo[def->iAmmoIndex] = w->reserve;
        ps->ammoclip[def->iClipIndex] = w->clip;
    }
    ps->weaponslots[1] = arms.engine[inv->slots[0]];
    ps->weaponslots[2] = arms.engine[inv->slots[1]];
    p->input.weapon = inv->disabled ? 0 : arms.engine[inv->selected];
    p->input.offhand = arms.engine[inv->offhand];
    return 1;
}

static int replaying;
void SpArmsReplaying(int active) { replaying = active; }

static void Sound(const char *name, const float *origin)
{
    if (replaying || !name || !*name)
        return;
    const snd_alias_t *alias = Com_PickSoundAlias(name);
    int id = alias ? SND_PlaySoundAlias(alias, 0, origin, 0, SASYS_CGAME) : 0;
    fprintf(stderr, "Weapon sound %s playback %d\n", name, id);
}

/* Script models are not part of the BSP. Clip the shot in local model
   space and keep the nearest surface. Damage triggers are transparent
   and only receive the part of the shot before that surface. */
static SpId Targets(SpWorld *w, SpId surface, trace_t *hit, const float *from,
                    const float *to, const WeaponDef *gun, int melee, int *location)
{
    extern void CM_TraceStaticModel(cStaticModel_t *, trace_t *, const float *, const float *, int);
    extern clipMap_t cm;
    extern int CM_TransformedBoxTrace(trace_t *, const float *, const float *, const float *,
                                      const float *, clipHandle_t, int, const float *, const float *);
    for (unsigned i = 1; i < w->host->count; ++i) {
        SpBody *b = w->bodies+i;
        SpEntity *e = w->host->entities+i;
        if (b->damageable <= 0 || !e->visible || b->dead || b->brush || !SpResolve(w->host,b->id))
            continue;
        const char *name = SpRead(w->records+i,"model");
        if (!name || strncasecmp(name,"xmodel/",7)) continue;
        cStaticModel_t model = {.xmodel = CL_RegisterModel(name)};
        if (!model.xmodel) continue;
        vec3_t axis[3];
        AnglesToAxis(e->pose.angles,axis);
        memcpy(model.origin,e->pose.origin,sizeof(vec3_t));
        for (int j = 0; j < 3; ++j)
            for (int k = 0; k < 3; ++k)
                model.invAxis[j][k] = axis[k][j];
        float fraction = hit->fraction;
        CM_TraceStaticModel(&model,hit,from,to,0x2806831);
        if (hit->fraction < fraction) surface = b->id;
    }
    SpId shooter = w->host->entities[0].pose.id;
    SpRayHit person = {.fraction=hit->fraction};
    int part = SpWeaponTrace(&person,from,to,shooter,gun->bRifleBullet);
    if (part) {
        hit->fraction = person.fraction;
        surface = person.surface;
        *location = part;
    }
    const vec3_t point = {0};
    for (unsigned i = 1; i < w->host->count; ++i) {
        SpBody *b = w->bodies+i;
        if (b->trigger != SP_DAMAGE || !b->brush || b->brush >= (unsigned)cm.numSubModels ||
            b->dead || !SpResolve(w->host,b->id)) continue;
        SpPose *p = &w->host->entities[i].pose;
        trace_t contact = {.fraction = hit->fraction};
        CM_TransformedBoxTrace(&contact,from,to,point,point,b->brush,-1,p->origin,p->angles);
        if (contact.startsolid || contact.fraction < hit->fraction)
            SpWeaponHit(b->id,shooter,arms.inv->current,gun,0,melee,from,to,contact.fraction);
    }
    return surface;
}

static int Fire(SpWorld *world, WeaponDef *def)
{
    const SpClock *s = &world->host->state;
    vec3_t forward, end, point = {0}, spot;
    AngleVectors(s->viewAngles, forward, NULL, NULL);
    for (int i = 0; i < 3; i++)
        end[i] = s->eye[i] + forward[i]*8192;
    trace_t hit;
    SpId surface = SpTrace(world, &hit, s->eye, end, point, point, 0x2806831);
    int part = 0;
    SpId shooter = world->host->entities[0].pose.id;
    SpGunNoise(shooter,s->eye);
    if (!hit.startsolid)
        surface = Targets(world,surface,&hit,s->eye,end,def,0,&part);
    if (!hit.startsolid) SpBulletPass(shooter,s->eye,end,hit.fraction);
    Sound(*def->szFireSoundPlayer ? def->szFireSoundPlayer : def->szFireSound, s->eye);
    ++arms.shots;
    fprintf(stderr, "Shot tick %u fraction %.4f\n", s->tick, hit.fraction);
    if (hit.fraction >= 1 || hit.startsolid)
        return 1;
    if (surface.generation)
        return SpWeaponHit(surface,shooter,arms.inv->current,def,part,0,s->eye,end,hit.fraction);
    for (int i = 0; i < 3; i++)
        spot[i] = s->eye[i] + (end[i]-s->eye[i])*hit.fraction;
    if (arms.hole) {
        const float color[4] = {1,1,1,1};
        MarkPoly *last = cg->activeMarkPolys.nextMark;
        CG_ImpactMark(arms.hole, spot, hit.normal, 0, color, 2);
        if (last != cg->activeMarkPolys.nextMark) ++arms.marks;
    }
    return 1;
}

static int Melee(SpWorld *world, WeaponDef *def)
{
    const SpClock *s = &world->host->state;
    vec3_t forward,end,point = {0};
    AngleVectors(s->viewAngles,forward,NULL,NULL);
    for (int j = 0; j < 3; ++j) end[j] = s->eye[j]+forward[j]*64;
    trace_t hit;
    SpId surface = SpTrace(world,&hit,s->eye,end,point,point,0x2806831);
    if (!hit.startsolid) {
        int part = 0;
        surface = Targets(world,surface,&hit,s->eye,end,def,1,&part);
        if (surface.generation)
            return SpWeaponHit(surface,world->host->entities[0].pose.id,arms.inv->current,
                               def,part,1,s->eye,end,hit.fraction);
    }
    fprintf(stderr,"Melee tick %u target %u fraction %.4f\n",s->tick,surface.slot,hit.fraction);
    return 1;
}

static void Throw(SpPlayer *p, int id)
{
    WeaponDef *def = BG_GetWeaponDef(id);
    SpClock *s = &p->scene->host->state;
    for (unsigned n = 0; n < SP_PROJECTILES; ++n) {
        Projectile *g = arms.grenades+n;
        if (g->index || g->id.generation)
            continue;
        g->owner = p->scene->host->entities[0].pose.id;
        g->index = arms.catalogue[id];
        int time = p->ps.grenadeTimeLeft > 0 ? p->ps.grenadeTimeLeft : def->iFuseTime;
        g->until = s->tick + (time + SP_TICK_MS-1)/SP_TICK_MS;
        memcpy(g->origin, s->eye, sizeof(g->origin));
        AngleVectors(s->viewAngles, g->velocity, NULL, NULL);
        for (int j = 0; j < 3; j++)
            g->velocity[j] = g->velocity[j]*def->iProjectileSpeed + s->velocity[j];
        g->velocity[2] += def->iProjectileSpeedUp;
        Sound(def->szFireSound, s->eye);
        ++arms.throws;
        fprintf(stderr, "Throw %s tick %u fuse %d\n", def->szInternalName, s->tick, time);
        return;
    }
}

static int Grenades(SpPlayer *p)
{
    /* A skipped draw must never append a new tick to a full burst list.
       Each live projectile can contribute at most one burst this tick. */
    arms.pending = 0;
    SpHost *h = p->scene->host;
    for (int i = 0; i < SP_PROJECTILES; ++i) {
        Projectile *g = arms.grenades+i;
        if (!g->index)
            continue;
        WeaponDef *def = BG_GetWeaponDef(arms.engine[g->index]);
        if (h->state.tick >= g->until) {
            if (!def->iExplosionRadius && !*def->szProjExplosionEffect && !*def->szProjExplosionSound) {
                g->index = 0;
                continue;
            }
            if (!SpWeaponBlast(g,def)) return 0;
            ++arms.bursts;
            fprintf(stderr, "Burst %s tick %u\n", def->szInternalName, h->state.tick);
            arms.burstsThisTick[arms.pending++] = *g;
            Sound(*def->szProjExplosionSound ? def->szProjExplosionSound : "grenade_explode_default", g->origin);
            if (SpResolve(h,g->owner)) SpEmit(h,g->owner,"grenade_exploded");
            g->index = 0;
            continue;
        }
        memcpy(arms.mission->flight[i].from,g->origin,sizeof(g->origin));
        arms.mission->flight[i].damage = def->iExplosionInnerDamage;
        CallsAdvanceFlight(p,g,i,def->parallelBounce,def->perpendicularBounce);
    }
    return 1;
}

int SpArmsEvents(SpPlayer *p, int first)
{
    SpHost *h = p->scene->host;
    SpInventory *inv = arms.inv;
    playerState_t *ps = &p->ps;
    if (ps->offHandIndex) inv->offhand = arms.catalogue[ps->offHandIndex];
    int previous = inv->current;
    inv->current = arms.catalogue[ps->weapon];
    if (previous != inv->current)
        fprintf(stderr,"Equipped %s tick %u\n", inv->items[inv->current].name,h->state.tick);
    inv->weaponState = ps->weaponstate;
    inv->ads = ps->fWeaponPosFrac;
    inv->aiming = inv->ads > .5f;
    inv->reloading = ps->weaponstate >= 5 && ps->weaponstate <= 9;
    if (inv->aiming) ++arms.aimed;
    if (inv->reloading) ++arms.reloaded;
    for (int i = 1; i <= inv->count; ++i) {
        SpWeapon *item = inv->items+i;
        if (!item->owned)
            continue;
        WeaponDef *def = BG_GetWeaponDef(arms.engine[i]);
        item->clip = ps->ammoclip[def->iClipIndex];
        item->reserve = ps->ammo[def->iAmmoIndex];
    }
    if (inv->current && h->state.tick % 10 == 0) {
        const SpWeapon *w = inv->items+inv->current;
        fprintf(stderr,"Ammo %u %s clip %d reserve %d\n",h->state.tick,w->name,w->clip,w->reserve);
    }
    if (!Grenades(p)) return 0;
    int binoculars = !!(arms.frame.pm_flags & 0x20000);
    for (int i = first; i < ps->eventSequence; i++) {
        int event = ps->events[i & 3];
        WeaponDef *def = BG_GetWeaponDef(ps->weapon);
        const char *notify = NULL;
        if (event == 0x9e || event == 0xa0) {
            if (!Fire(p->scene, def)) return 0;
            notify = "weapon_fired";
        } else if (event == 0x96 || event == 0x97) {
            Sound(*def->szReloadSoundPlayer ? def->szReloadSoundPlayer : def->szReloadSound, h->state.eye);
            notify = "reload";
        } else if (event == 0xa3) {
            Sound(def->meleeSwipeSound,h->state.eye);
        } else if (event == 0xa4) {
            if (!Melee(p->scene,def)) return 0;
            notify = "melee";
        } else if (event == 0xa6) {
            Throw(p, ps->eventParms[i & 3]);
            notify = "grenade_fire";
        } else if (event >= 0xa8 && event <= 0xab) {
            static const char *names[] = {"binocular_enter","binocular_exit","binocular_fire","binocular_release"};
            /* Dropping the optics and finishing the weapon change can
               both report exit. Send just the transition to the script. */
            if (event == 0xa9 && !binoculars) continue;
            if (event <= 0xa9) binoculars = event == 0xa8;
            notify = names[event-0xa8];
        }
        if (notify && !SpEmit(h, h->entities[0].pose.id, notify))
            return 0;
    }
    arms.previousWeapon = arms.frame.weapon;
    arms.previousZoom = arms.frame.fWeaponPosFrac;
    arms.frame = *ps;
    return 1;
}

int SpArmsCheck(int fixture)
{
    fprintf(stderr,"Weapons checked: %u shots, %u marks, %u throws, %u bursts, %u aim ticks, %u reload ticks\n",
            arms.shots,arms.marks,arms.throws,arms.bursts,arms.aimed,arms.reloaded);
    if (fixture) return arms.throws >= 2 && arms.bursts >= 2 && arms.effects == arms.bursts;
    return arms.shots && arms.marks && arms.aimed && arms.reloaded;
}

extern EffectTemplate *FX_RegisterEffect(const char *);
extern float FX_GetEffectLength(EffectTemplate *);
extern void FX_PlayEffect(EffectTemplate *, const float *, const float *);

static void WorldEffect(const char *name, const float *origin, const float *forward, const float *up)
{
    extern void FX_PlaySimpleEffect(EffectTemplate *, const float *);
    extern void FX_PlayOrientedEffect(EffectTemplate *, const float *, const float *, const float *);
    EffectTemplate *effect = FX_RegisterEffect(name);
    if (!effect) return;
    if (up) FX_PlayOrientedEffect(effect,origin,forward,up);
    else if (forward) FX_PlayEffect(effect,origin,forward);
    else FX_PlaySimpleEffect(effect,origin);
    float life = FX_GetEffectLength(effect);
    if (life > 0 && life < 3600000 && cg->time+life > arms.effectEnd)
        arms.effectEnd = cg->time+(int)ceilf(life);
    if (getenv("COD2_CAMPAIGN_TRACE"))
        fprintf(stderr,"Effect %s tick %d at %.1f %.1f %.1f\n",name,cg->time/SP_TICK_MS,
                origin[0],origin[1],origin[2]);
}

/* A saved tick never owns a burst that is waiting for its first draw.
   Keep the render queue separate, including at a cap below the tick rate. */
void SpArmsQueueBursts(void)
{
    for (unsigned i = 0; i < arms.pending && arms.queuedCount < SP_COMMANDS; ++i)
        arms.queued[arms.queuedCount++] = arms.burstsThisTick[i];
    arms.pending = 0;
}

static void Effects(refdef_t *camera)
{
    /* RenderScene always consumes the scheduled effect lists. Refresh
       both counts even on a quiet frame: the previous draw may have
       retired effects, and the FX clock can lag behind sparse views. */
    extern FxImpactTable *CG_RegisterImpactEffects(const char *);
    extern void FX_AdjustTime(int), CL_FX_AdjustCamera(refdef_t *);
    extern void R_UpdateEffectsNonBolt(void), R_UpdateEffectsBolt(void);
    FX_AdjustTime(camera->time);
    CL_FX_AdjustCamera(camera);
    SpVehicleStartFx();
    vec3_t origin, direction;
    const char *name;
    while ((name = SpNextEffect(&arms.fxCursor,origin,direction)))
        WorldEffect(name,origin,direction,NULL);
    SpLoopEffects(arms.loopTime,camera->time,camera->vieworg,WorldEffect);
    arms.loopTime = camera->time;
    SpArmsQueueBursts();
    for (unsigned i = 0; i < arms.queuedCount; ++i) {
        Projectile *g = arms.queued+i;
        WeaponDef *def = BG_GetWeaponDef(arms.engine[g->index]);
        EffectTemplate *effect = NULL;
        if (*def->szProjExplosionEffect)
            effect = FX_RegisterEffect(def->szProjExplosionEffect);
        else {
            if (!arms.impacts) arms.impacts = CG_RegisterImpactEffects(getenv("COD2_CAMPAIGN_MAP"));
            /* The grenade impact row has 23 surface columns. Air bursts
               have no surface and use its default entry. */
            if (arms.impacts && arms.impacts->table)
                effect = ((EffectTemplate **)arms.impacts->table)[9*23];
        }
        if (effect) {
            FX_PlayEffect(effect,g->origin,(vec3_t){0,0,1});
            /* Sparse training frames would silently stretch the lifetime:
               the FX clock advances by at most 200 ms per draw. */
            float life = FX_GetEffectLength(effect);
            if (life > 0 && life < 3600000 && camera->time+life > arms.effectEnd)
                arms.effectEnd = camera->time+(int)ceilf(life);
            ++arms.effects;
            fprintf(stderr,"Burst effect %s at %d ms, length %.0f ms\n",def->szInternalName,camera->time,life);
        }
    }
    arms.queuedCount = 0;
    R_UpdateEffectsNonBolt();
    R_UpdateEffectsBolt();
}

void SpArmsDiscardBursts(void)
{
    arms.fxCursor = SpEffectCount();
    arms.pending = 0;
}

int SpArmsBurstPending(int time)
{
    return arms.pending || arms.fxCursor != SpEffectCount() || time <= arms.effectEnd;
}

/* Return the clear radius in half-screen heights. The outside of a
   zoomed scope is black even though the scene extends behind it. */
static float Zoom(refdef_t *camera, playerState_t *ps)
{
    int id = BG_GetViewmodelWeaponIndex(ps);
    if (id && arms.guns[id].object && !SpPlayerAtGun(arms.mission->world)) {
        WeaponDef *def = BG_GetWeaponDef(id);
        if (def->fAdsZoomFov > 0) {
            camera->fov_x += ps->fWeaponPosFrac * (def->fAdsZoomFov-camera->fov_x);
            double half = tan(camera->fov_x*(M_PI/360))*camera->height/camera->width;
            camera->fov_y = (float)(atan(half)*(360/M_PI));
        }
        if (ps->fWeaponPosFrac > 0 && def->szOverlayMaterial && *def->szOverlayMaterial)
            return .9f*fminf(def->overlayWidth,def->overlayHeight)/480;
    }
    return 0;
}

float SpArmsZoom(refdef_t *camera)
{
    return Zoom(camera,&arms.frame);
}

/* The scope is a screen overlay. At full zoom the back of the physical
   sight would cover the entire view. Use the SP weapon's own artwork,
   size and transition fractions, leaving animation time running. */
void SpArmsReticle(const refdef_t *camera)
{
    playerState_t *ps = &cg->predictedPlayerState;
    int id = BG_GetViewmodelWeaponIndex(ps);
    if (!id || !arms.guns[id].object || ps->fWeaponPosFrac <= 0) return;
    MaterialHandle material = cg_weaponsArray[id].hADSOverlay;
    if (!material) return;
    const WeaponDef *def = BG_GetWeaponDef(id);
    float fade = cg->playerEntity.bPositionToADS ? def->fAdsZoomInFrac : def->fAdsZoomOutFrac;
    float alpha = ps->fWeaponPosFrac >= 1 ? 1 :
        fade > 0 ? 1-(1-ps->fWeaponPosFrac)/fade : 0;
    if (alpha <= .01f) return;
    float scale = camera->height / 480.f;
    float w = def->overlayWidth*scale, h = def->overlayHeight*scale;
    if (w <= 0 || h <= 0) return;
    float x = (camera->width-w)*.5f, y = (camera->height-h)*.5f;
    const float color[] = {1,1,1,alpha};
    re.DrawStretchPic(x,y,w,h,0,0,1,1,color,material);
    CG_DrawFrameOverlay(x,x+w,y,y+h,color,material);
}

void SpArmsDraw(refdef_t *camera, const float *angles)
{
    playerState_t *ps = &cg->predictedPlayerState;
    *ps = arms.frame;
    if (spDrawTime.fraction < 1 && arms.previousWeapon == ps->weapon)
        ps->fWeaponPosFrac = arms.previousZoom+spDrawTime.fraction*(ps->fWeaponPosFrac-arms.previousZoom);
    if (angles) memcpy(ps->viewangles,angles,sizeof(ps->viewangles));
    int id = BG_GetViewmodelWeaponIndex(ps);
    cg->time = camera->time;
    cg->clientFrame++;
    cg->frametime = spDrawTime.elapsed;
    cg->refdef = *camera;
    Zoom(camera,ps);
    /* Set distance culling from the final view even with no weapon.
       A zero LOD scale admits distant grass ahead of weather effects. */
    re.SetLodOrigin(camera);
    if (id && arms.guns[id].object && !SpPlayerAtGun(arms.mission->world)) {
        CG_WeaponRunXModelAnims(ps, &cg_weaponsArray[id]);
        if (ps->fWeaponPosFrac == 0) cg->playerEntity.bPositionToADS = 1;
        if (ps->fWeaponPosFrac == 1) cg->playerEntity.bPositionToADS = 0;
        if (!cg_weaponsArray[id].hADSOverlay || ps->fWeaponPosFrac < 1)
            SpRigDraw(&arms.guns[id], camera->vieworg, ps->viewangles, 1, 0);
    }
    Effects(camera);
    for (int i = 0; i < SP_PROJECTILES; ++i) {
        Projectile *g = arms.grenades+i;
        if (!g->index || !arms.models[g->index])
            continue;
        GfxEntity ent = {.reType = (refEntityType_t)1, .renderFxFlags = 0x80};
        memset(ent.materialRGBA,255,sizeof(ent.materialRGBA));
        memcpy(ent.origin, g->origin, sizeof(ent.origin));
        if (spDrawTime.fraction < 1) {
            const float *from = arms.mission->flight[i].from;
            for (int j = 0; j < 3; ++j)
                ent.origin[j] = from[j]+spDrawTime.fraction*(g->origin[j]-from[j]);
        }
        memcpy(ent.lighting.origin,ent.origin,sizeof(ent.origin));
        AnglesToAxis((vec3_t){0,0,0}, ent.axis);
        R_AddRefEntityToScene(&ent, (GfxModel){.model = arms.models[g->index]}, NULL);
    }
}

#include "save_arms.inc"
