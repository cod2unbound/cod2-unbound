#include "probe.h"
#include "player.h"
#include "save_state.h"

extern const SpField spMotionFields[];

static int WorldField(SpBuffer *out, const void *object, const SpField *field)
{
    if (!strcmp(field->type, "motion")) {
        SpFields(out, (const byte *)object + field->offset, spMotionFields, NULL);
        return 1;
    }
    const SpWorld *w = object;
    if (!strcmp(field->type, "body[]")) {
        for (unsigned i = 0; i < w->host->count; ++i)
            SpFields(out, &w->bodies[i], spBodyFields, WorldField);
    } else if (!strcmp(field->type, "string-pairs[]")) {
        for (unsigned i = 0; i < w->host->count; ++i) {
            SpRecord r = w->records[i];
            SpNumber(out, r.count);
            for (unsigned j = 0; j < r.count; ++j) {
                SpString(out, r.fields[j].key);
                SpString(out, r.fields[j].value);
            }
        }
    } else
        return 0;
    return 1;
}

static int PlayerField(SpBuffer *out, const void *object, const SpField *field)
{
    const SpPlayer *p = object;
    if (!strcmp(field->type, "usercmd")) {
        const usercmd_t *c = &p->previous;
        SpNumber(out, c->serverTime);
        SpNumber(out, c->buttons);
        SpNumber(out, c->weapon);
        SpNumber(out, c->offHandIndex);
        SpWords(out, c->angles, 3);
        SpNumber(out, c->forwardmove);
        SpNumber(out, c->rightmove);
    } else if (!strcmp(field->type, "mantle")) {
        const MantleState *m = &p->ps.mantleState;
        SpWords(out, &m->yaw, 1);
        SpNumber(out, m->timer);
        SpNumber(out, m->transIndex);
        SpNumber(out, m->flags);
    } else if (!strcmp(field->type, "local-command")) {
        const SpInput *in = &p->input;
        SpNumber(out, in->forward);
        SpNumber(out, in->right);
        SpNumber(out, in->buttons);
        SpNumber(out, in->use);
        SpWords(out, &in->pitch, 1);
        SpWords(out, &in->yaw, 1);
    } else
        return 0;
    return 1;
}

static const SpField animation[] = {
    SP_FIELD(playerState_t, legsTimer, "i32"), SP_FIELD(playerState_t, legsAnim, "i32"),
    SP_FIELD(playerState_t, torsoTimer, "i32"), SP_FIELD(playerState_t, torsoAnim, "i32"),
    SP_FIELD(playerState_t, legsAnimDuration, "i32"), SP_FIELD(playerState_t, torsoAnimDuration, "i32"),
    SP_FIELD(playerState_t, weapAnim, "i32"), SP_FIELD(playerState_t, weapon, "i32"),
    SP_FIELD(playerState_t, weaponTime, "i32"), SP_FIELD(playerState_t, weaponDelay, "i32"),
    SP_FIELD(playerState_t, weaponstate, "i32"), SP_FIELD(playerState_t, fWeaponPosFrac, "f32"),
    SP_FIELD(playerState_t, damageTimer, "i32"), SP_FIELD(playerState_t, stats, "i32[6]"),
    SP_FIELD(playerState_t, ammo, "i32[128]"), SP_FIELD(playerState_t, ammoclip, "i32[128]"),
    SP_FIELD(playerState_t, weapons, "i32[4]"), SP_FIELD(playerState_t, eventParms, "i32[4]"),
    SP_FIELD(playerState_t, eFlags, "i32"), SP_FIELD(playerState_t, oldEventSequence, "i32"), {0}
};

unsigned SpCapture(SpBuffer *out, const SpMission *m, const SpPlayer *player)
{
    const SpHost *h = m->world->host;
    if (h->pending || h->state.remainder || h->count > h->capacity || player->scene != m->world) {
        out->failed = 1;
        return 0;
    }
    SpFields(out, &h->state, spClockFields, NULL);
    SpNumber(out, h->count);
    SpNumber(out, h->firstFree);
    for (unsigned i = 0; i < h->count; ++i)
        SpFields(out, &h->entities[i], spEntityFields, NULL);
    SpFields(out, m->world, spWorldFields, WorldField);
    SpFields(out, player, spPlayerFields, PlayerField);
    SpFields(out, &player->ps, animation, NULL);
    return SpCaptureVM(out);
}
