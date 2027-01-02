#include "world.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

const SpField spBodyFields[] = {
    SP_FIELD(SpBody, id, "slot+generation"), SP_FIELD(SpBody, target, "slot+generation"),
    SP_FIELD(SpBody, nextTarget, "slot+generation"), SP_FIELD(SpBody, move, "motion"),
    SP_FIELD(SpBody, contents, "mask"),
    SP_FIELD(SpBody, turn, "motion"), SP_FIELD(SpBody, solid, "bool"),
    SP_FIELD(SpBody, brush, "u32"), SP_FIELD(SpBody, trigger, "i32"),
    SP_FIELD(SpBody, deckMin, "vec2"), SP_FIELD(SpBody, deckMax, "vec2"),
    SP_FIELD(SpBody, deckZ, "f32"), SP_FIELD(SpBody, deck, "bool"),
    SP_FIELD(SpBody, radius, "f32"), SP_FIELD(SpBody, height, "f32"),
    SP_FIELD(SpBody, inside, "bool"), SP_FIELD(SpBody, fired, "bool"),
    SP_FIELD(SpBody, health, "i32"), SP_FIELD(SpBody, dead, "bool"), SP_FIELD(SpBody, damageable, "i32"), {0}
};
const SpField spMotionFields[] = {
    SP_FIELD(SpMotion, from, "vec3"), SP_FIELD(SpMotion, to, "vec3"),
    SP_FIELD(SpMotion, start, "u32"), SP_FIELD(SpMotion, duration, "u32"),
    SP_FIELD(SpMotion, accelerate, "f32"), SP_FIELD(SpMotion, decelerate, "f32"),
    SP_FIELD(SpMotion, gravity, "f32"), {0}
};
const SpField spWorldFields[] = {
    SP_FIELD(SpWorld, start, "slot+generation"), SP_FIELD(SpWorld, vehicle, "slot+generation"),
    SP_FIELD(SpWorld, blockedButtons, "mask"), SP_FIELD(SpWorld, healthShield, "bool"),
    SP_FIELD(SpWorld, playerIgnoresRadiusDamage, "bool"),
    SP_FIELD(SpWorld, playerStance, "i32"),
    SP_FIELD(SpWorld, using, "bool"), SP_FIELD(SpWorld, records, "string-pairs[]"),
    SP_FIELD(SpWorld, bodies, "body[]"), {0}
};

const char *SpRead(const SpRecord *r, const char *name)
{
    for (unsigned i = 0; i < r->count; i++)
        if (!strcasecmp(r->fields[i].key, name))
            return r->fields[i].value;
    return NULL;
}

static char *Quoted(char **p)
{
    while (**p && (unsigned char)**p <= ' ')
        ++*p;
    if (**p != '"')
        return NULL;
    char *start = ++*p;
    char *end = strchr(start, '"');
    if (!end)
        return NULL;
    *end = 0;
    *p = end + 1;
    return start;
}

/* The collision loader already checked the lump limits. Do not edit the
   renderer's copy, even while tokenizing the strings. */
int SpParse(SpHost *h, SpRecord *records, const char *text, size_t length)
{
    if (!length || length > (16u << 20))
        return 0;
    char *p = SpAlloc(h, length + 1);
    if (!p)
        return 0;
    memcpy(p, text, length);
    for (;;) {
        while (*p && (unsigned char)*p <= ' ')
            p++;
        if (!*p)
            return 1;
        if (*p++ != '{')
            return 0;
        SpPair pairs[512];
        unsigned count = 0;
        for (;;) {
            while (*p && (unsigned char)*p <= ' ')
                p++;
            if (*p == '}') {
                p++;
                break;
            }
            if (count == 512 || !(pairs[count].key = Quoted(&p)) ||
                !(pairs[count].value = Quoted(&p)))
                return 0;
            count++;
        }
        SpEntity *e = SpSpawn(h);
        if (!e)
            return 0;
        SpRecord *r = records + e->pose.id.slot;
        r->fields = SpAlloc(h, count * sizeof(*pairs));
        if (!r->fields)
            return 0;
        memcpy(r->fields, pairs, count * sizeof(*pairs));
        r->count = count;
    }
}

static const char *Value(const SpRecord *r, const char *name)
{
    const char *value = SpRead(r, name);
    return value ? value : "";
}

static unsigned Bucket(const char *s)
{
    unsigned v = 0;
    while (*s)
        v = v * 31 + (unsigned char)*s++;
    return v % 4096;
}

/* Index possible colliders, never their solidity or transform. Deletion
   and slot reuse are safe because each trace still resolves the live body.
   Keep the old scan order for equal hit fractions. */
void SpIndexCollider(SpWorld *w, unsigned slot)
{
    if (!slot || slot >= w->host->count) return;
    unsigned n = w->traceCount;
    while (n && w->traceSlots[n-1] > slot) --n;
    if (n && w->traceSlots[n-1] == slot) return;
    memmove(w->traceSlots+n+1,w->traceSlots+n,(w->traceCount-n)*sizeof(unsigned));
    w->traceSlots[n] = slot;
    ++w->traceCount;
}

int SpPrepare(SpWorld *w, SpHost *h, SpRecord *records, const char *map)
{
    *w = (SpWorld){.host = h, .records = records, .mapGeneration = h->state.nextGeneration};
    w->bodies = SpAlloc(h, h->capacity * sizeof(SpBody));
    w->traceSlots = SpAlloc(h, h->capacity * sizeof(unsigned));
    unsigned *chain = SpAlloc(h, h->capacity * sizeof(unsigned));
    unsigned buckets[4096] = {0};
    if (!w->bodies || !w->traceSlots || !chain || !h->count)
        return 0;
    for (unsigned i = h->count - 1; i; i--) {
        SpRecord *r = records + i;
        SpEntity *e = &h->entities[i];
        SpBody *b = &w->bodies[i];
        b->id = e->pose.id;
        const char *cls = Value(r, "classname"), *name = Value(r, "targetname");
        const char *model = Value(r, "model");
        float *o = e->pose.origin, *a = e->pose.angles;
        sscanf(Value(r, "origin"), "%f %f %f", o, o+1, o+2);
        if (sscanf(Value(r, "angles"), "%f %f %f", a, a+1, a+2) != 3)
            a[1] = strtof(Value(r, "angle"), NULL);
        if (*name) {
            unsigned key = Bucket(name);
            chain[i] = buckets[key];
            for (unsigned j = chain[i]; j; j = chain[j])
                if (!strcmp(name, Value(records+j, "targetname"))) {
                    b->nextTarget = h->entities[j].pose.id;
                    break;
                }
            buckets[key] = i;
        }
        if (!strcmp(cls, "info_player_start")) {
            w->starts++;
            w->start = b->id;
        }
        if (!strcmp(cls, "script_vehicle") &&
            (!strcmp(Value(r, "script_noteworthy"), "startinside") ||
             (!strcmp(map, "rhine") && !strcmp(name, "player_lvt"))))
            w->vehicle = b->id;
        if (!strcmp(cls, "trigger_radius")) {
            const char *wait = SpRead(r, "wait");
            int once = (atoi(Value(r, "spawnflags")) & 16) || (wait && strtof(wait, NULL) <= 0);
            b->trigger = once ? SP_ONCE : SP_TOUCH;
        } else if (!strcmp(cls, "trigger_multiple") || !strcmp(cls, "trigger_friendlychain"))
            b->trigger = SP_TOUCH;
        else if (!strcmp(cls, "trigger_once"))
            b->trigger = SP_ONCE;
        else if (!strcmp(cls, "trigger_use") || !strcmp(cls, "trigger_use_touch"))
            b->trigger = SP_USE;
        else if (!strcmp(cls, "trigger_lookat"))
            b->trigger = SP_LOOK;
        else if (!strcmp(cls, "trigger_damage"))
            b->trigger = SP_DAMAGE;
        b->radius = strtof(Value(r, "radius"), NULL);
        b->height = strtof(Value(r, "height"), NULL);
        b->health = atoi(Value(r, "health"));
        if (b->trigger)
            ++w->triggers;
        int volume = !strcmp(cls, "info_volume");
        if (model[0] == '*' && (b->trigger || volume || !strcmp(cls, "script_brushmodel"))) {
            b->brush = (unsigned)strtoul(model + 1, NULL, 10);
            b->solid = !b->trigger && !volume;
            if (b->solid) b->contents = 1;
            ++w->brushes;
        }
        e->visible = (*model && !b->trigger && !strncmp(cls, "script_", 7)) ||
                     !strncmp(cls, "weapon_", 7);
        e->pose.model = b->brush;
    }
    for (unsigned i = 1; i < h->count; ++i) {
        if (w->bodies[i].brush) SpIndexCollider(w,i);
        const char *target = Value(records+i, "target");
        if (!*target)
            continue;
        for (unsigned j = buckets[Bucket(target)]; j; j = chain[j])
            if (!strcmp(target, Value(records+j, "targetname"))) {
                w->bodies[i].target = h->entities[j].pose.id;
                ++w->targets;
                break;
            }
    }
    w->bodies[0].id = h->entities[0].pose.id;
    SpEntity *spawn = SpResolve(h, w->vehicle.generation ? w->vehicle : w->start);
    if (spawn) {
        SpPose *player = &h->entities[0].pose;
        memcpy(player->origin, spawn->pose.origin, sizeof(player->origin));
        memcpy(player->angles, spawn->pose.angles, sizeof(player->angles));
        memcpy(h->state.player.feet, player->origin, sizeof(player->origin));
        h->state.player.yaw = player->angles[1] * (float)(M_PI / 180);
        if (w->vehicle.generation)
            return SpLink(h, player->id, w->vehicle);
    }
    return 1;
}

SpBody *SpBodyFor(SpWorld *w, SpId id)
{
    if (!SpResolve(w->host, id))
        return NULL;
    SpBody *b = w->bodies + id.slot;
    if (b->id.generation != id.generation)
        *b = (SpBody){.id = id};
    return b;
}

const char *SpPickupName(SpWorld *w, SpId id)
{
    if (!SpResolve(w->host,id)) return NULL;
    const char *name = SpRead(w->records+id.slot,"classname");
    if (!name || strncmp(name,"weapon_",7)) return NULL;
    /* A separate model can mark a hidden weapon. Its trigger stays
       available until the first pickup, regardless of hide or show. */
    return SpBodyFor(w,id)->fired ? NULL : name+7;
}

/* Lay the weapon on its side, pointing along the slope. */
static void RestAngles(float *angles, const float *normal)
{
    float radians = (float)(M_PI / 180);
    float pitch = angles[0]*radians, yaw = angles[1]*radians;
    float f[3] = {cosf(pitch)*cosf(yaw),cosf(pitch)*sinf(yaw),-sinf(pitch)};
    float dot = f[0]*normal[0]+f[1]*normal[1]+f[2]*normal[2];
    for (int i = 0; i < 3; ++i) f[i] -= normal[i]*dot;
    float length = hypotf(f[0],f[1]);
    angles[0] = atan2f(-f[2],length)/radians;
    if (length > 0) angles[1] = atan2f(f[1],f[0])/radians;
    angles[2] = 90;
}

int SpPlaceMapPickup(SpWorld *w, SpId id)
{
    if (id.generation > w->mapGeneration || !SpPickupName(w,id) ||
        (atoi(Value(w->records+id.slot,"spawnflags")) & 1))
        return 1;
    SpEntity *e = w->host->entities+id.slot;
    SpBody *b = w->bodies+id.slot;
    if (e->parent.generation || b->move.duration || b->turn.duration) return 1;
    float start[3], end[3], normal[3];
    memcpy(start,e->pose.origin,sizeof(start));
    memcpy(end,start,sizeof(end));
    end[2] -= 4096;
    float fraction = w->itemTrace(w,start,end,normal);
    if (fraction < 0) {
        start[2] -= 15;
        fraction = w->itemTrace(w,start,end,normal);
        if (fraction < 0) return 0;
    }
    e->pose.origin[2] = start[2]+fraction*(end[2]-start[2]);
    if (fraction < 1) RestAngles(e->pose.angles,normal);
    return 1;
}

int SpTakePickup(SpWorld *w, SpId id)
{
    if (!SpPickupName(w,id)) return 0;
    w->bodies[id.slot].fired = 1;
    w->host->entities[id.slot].visible = 0;
    return SpEmit(w->host,id,"trigger");
}

int SpMove(SpWorld *w, SpId id, int turn, const float *to, float time, float accel, float decel)
{
    SpBody *b = SpBodyFor(w, id);
    if (!b || !(time > 0 && time <= 3600 && accel >= 0 && decel >= 0 && accel+decel <= time))
        return 0;
    SpPose *pose = &w->host->entities[id.slot].pose;
    SpMotion *m = turn ? &b->turn : &b->move;
    m->start = w->host->state.tick;
    m->duration = (unsigned)ceilf(time * 20);
    m->gravity = 0;
    m->accelerate = accel / time;
    m->decelerate = decel / time;
    memcpy(m->from, turn ? pose->angles : pose->origin, sizeof(m->from));
    memcpy(m->to, to, sizeof(m->to));
    return 1;
}

int SpGravity(SpWorld *w, SpId id, const float *velocity, float time, float gravity)
{
    SpEntity *e = SpResolve(w->host,id);
    if (!e || !(time > 0 && time <= 3600)) return 0;
    float to[3];
    for (unsigned j = 0; j < 3; ++j)
        to[j] = e->pose.origin[j] + time*velocity[j];
    to[2] -= .5f*gravity*time*time;
    if (!SpMove(w,id,0,to,time,0,0)) return 0;
    w->bodies[id.slot].move.gravity = gravity;
    return 1;
}

static int Animate(SpHost *h, SpId id, SpMotion *m, float *out, const char *done)
{
    if (!m->duration)
        return 1;
    unsigned age = h->state.tick - m->start;
    if (age >= m->duration) {
        memcpy(out, m->to, sizeof(m->to));
        m->duration = 0;
        return SpEmit(h, id, done);
    }
    float t = (float)age / m->duration, a = m->accelerate, d = m->decelerate;
    float area = 1 - (a+d)*.5f;
    float distance = t < a ? .5f*t*t/a :
                     t > 1-d ? area - .5f*(1-t)*(1-t)/d : t - a*.5f;
    for (int i = 0; i < 3; i++)
        out[i] = m->from[i] + (m->to[i] - m->from[i]) * (distance / area);
    if (m->gravity) {
        float duration = .001f*SP_TICK_MS*m->duration;
        out[2] += .5f*m->gravity*duration*duration*t*(1-t);
    }
    return 1;
}

int SpHurt(SpWorld *w, SpId id, int damage)
{
    return SpHurtBy(w,id,damage,(SpId){0});
}

int SpHurtBy(SpWorld *w, SpId id, int damage, SpId attacker)
{
    SpBody *b = SpBodyFor(w, id);
    if (!b || b->dead || b->damageable < 0 || damage <= 0)
        return 0;
    /* A lethal first hit can leave the player one point. Mission
       hazards explicitly drop this protection around scripted kills. */
    if (!id.slot && w->healthShield && b->health > 1 && damage >= b->health)
        damage = b->health-1;
    if (!SpEmit(w->host, id, "damage"))
        return 0;
    SpCommand *event = &w->host->queue[w->host->pending-1];
    event->amount = damage;
    event->attacker = attacker;
    if (b->trigger == SP_DAMAGE) {
        if (!SpEmit(w->host, id, "trigger")) return 0;
        w->host->queue[w->host->pending-1].attacker = attacker;
    }
    if (b->health > 0 && (b->health -= damage) <= 0) {
        b->dead = 1;
        b->solid = 0;
        /* A vehicle keeps its wreck unless the script explicitly hides
           it, for example to substitute an animated sinking hull. */
        if (!w->records || strcmp(Value(w->records+id.slot,"classname"),"script_vehicle"))
            w->host->entities[id.slot].visible = 0;
        if (!SpEmit(w->host, id, "death")) return 0;
        w->host->queue[w->host->pending-1].attacker = attacker;
    }
    return 1;
}

int SpAdvanceMovers(SpWorld *w)
{
    SpHost *h = w->host;
    for (unsigned i = 1; i < h->count; i++) {
        SpEntity *e = &h->entities[i];
        SpBody *b = SpBodyFor(w, e->pose.id);
        if (!b || b->dead)
            continue;
        if (!Animate(h, b->id, &b->move, e->pose.origin, "movedone") ||
            !Animate(h, b->id, &b->turn, e->pose.angles, "rotatedone"))
            return 0;
    }
    SpSyncLinks(h);
    return 1;
}

int SpWorldTick(SpWorld *w, int use, SpContact contact)
{
    return SpAdvanceMovers(w) && SpCheckTriggers(w, use, contact);
}

/* A single press belongs to one target. Keep physical contact separate
   from reach so that istouching still reports the actual brush overlap. */
static unsigned UseTarget(SpWorld *w)
{
    float best = INFINITY;
    unsigned target = 0;
    for (unsigned i = 1; i < w->host->count; ++i) {
        SpBody *b = w->bodies+i;
        if (b->dead || b->fired) continue;
        SpEntity *e = w->host->entities+i;
        int offer = !b->trigger && e->visible && !strcmp(Value(w->records+i,"useable"),"1")
            && *Value(w->records+i,"hintstring");
        if ((!offer && b->trigger != SP_USE) || !SpResolve(w->host,b->id)) continue;
        float score = b->inside ? -256 : INFINITY;
        if (w->useScore && (offer || (b->brush && !strcmp(Value(w->records+i,"classname"),"trigger_use"))))
            score = w->useScore(w,b,&e->pose);
        if (score < best) {
            best = score;
            target = i;
        }
    }
    return target;
}

const char *SpUseHint(SpWorld *w)
{
    unsigned i = UseTarget(w);
    const char *hint = i ? SpRead(w->records+i,"hintstring") : NULL;
    return hint && *hint ? hint : NULL;
}

int SpCheckTriggers(SpWorld *w, int use, SpContact contact)
{
    SpHost *h = w->host;
    const float *p = h->entities[0].pose.origin;
    memcpy(h->state.player.feet, p, sizeof(h->state.player.feet));
    for (unsigned i = 1; i < h->count; i++) {
        SpBody *b = w->bodies + i;
        if (!b->trigger || b->dead || b->fired || b->trigger == SP_DAMAGE || !SpResolve(h, b->id))
            continue;
        /* SP_trigger_multiple omits the player contents bit on flag 8.
           Actor and vehicle contacts are checked independently. */
        if ((b->trigger == SP_ONCE || b->trigger == SP_TOUCH) &&
            (atoi(Value(w->records+i,"spawnflags")) & 8))
            continue;
        SpPose *pose = &h->entities[i].pose;
        const float *o = pose->origin;
        int inside = b->trigger == SP_LOOK ? w->look && w->look(b,pose,&h->state) :
            b->brush ? contact && contact(b, pose, p) :
            b->radius > 0 && hypotf(p[0]-o[0], p[1]-o[1]) <= b->radius &&
            p[2] <= o[2]+b->height && p[2]+72 >= o[2];
        if (inside && b->trigger == SP_USE && !b->brush &&
            !strncmp(Value(w->records+i,"classname"),"actor_",6))
            inside = w->look && w->look(b,pose,&h->state);
        /* G_TouchTriggers calls Touch_Multi on each overlapping frame.
           An objective may begin listening only after its defenders die,
           while the player is still inside. Keep chain crossings on entry. */
        if (inside && b->trigger != SP_USE && (!b->inside || b->trigger == SP_LOOK ||
            (b->trigger == SP_TOUCH && strcmp(Value(w->records+i,"classname"),"trigger_friendlychain")))) {
            if (!SpEmit(h, b->id, "trigger"))
                return 0;
            b->fired = b->trigger == SP_ONCE;
        }
        b->inside = inside;
    }
    if (use && !w->using) {
        unsigned i = UseTarget(w);
        if (i && !SpEmit(h,w->bodies[i].id,"trigger")) return 0;
    }
    w->using = use;
    return 1;
}
