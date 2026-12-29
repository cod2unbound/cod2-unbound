/* One candidate mission per process, as for the normal script worker.
   A restore replays only the small local input alphabet. No file offset,
   string, script value or entity reference becomes a live engine pointer. */
#include "probe.h"
#include "player.h"
#include "save_state.h"
#include "save_worker.h"
#include "progress.h"
#include <CommonCrypto/CommonDigest.h>

extern void BG_RegisterDvars(void);
extern unsigned SpCapture(SpBuffer *, const SpMission *, const SpPlayer *);
enum { MAX_TICKS = 72000 };
static const char keys[] = ".wasdjlcpxek";
typedef struct {
    SpMission *mission;
    SpPlayer player;
    int collision, profile;
    SpBuffer events;
} Session;

static int Step(SpHost *host)
{
    Session *s = host->context;
    SpPlayer *p = &s->player;
    SpInventory *inv = &s->mission->inventory;
    inv->buttons = p->input.buttons;
    inv->use = p->input.use;
    if (inv->frozen) {
        p->input.forward = p->input.right = p->input.use = p->input.buttons = 0;
    }
    int ok = s->collision ? SpPlayerStep(p) : SpWorldTick(p->scene, p->input.use, NULL);
    return ok && SpMissionTick(host);
}

static void Events(const SpFrame *frame, void *ctx)
{
    Session *s = ctx;
    s->events.size = 0;
    SpNumber(&s->events, frame->commands);
    for (unsigned i = 0; i < frame->commands; ++i)
        SpFields(&s->events, frame->events + i, spCommandFields, NULL);
}

static int Advance(Session *s, unsigned char key)
{
    SpInput *in = &s->player.input;
    in->forward = key == 'w' ? 127 : key == 's' ? -127 : 0;
    in->right = key == 'd' ? 127 : key == 'a' ? -127 : 0;
    in->buttons = key == 'c' ? 0x200 : key == 'p' ? 0x100 : key == 'x' ? 0x400 : 0;
    /* Briefing scripts watch the fire button to skip their own waits. */
    if (key == 'k')
        in->buttons |= 1;
    in->use = key == 'e';
    in->yaw += key == 'j' ? 15 : key == 'l' ? -15 : 0;
    return SpAdvance(s->mission->world->host, SP_TICK_MS, Step, Events, s) && !s->events.failed;
}

static void Digest(const SpBuffer *b)
{
    unsigned char hash[CC_SHA256_DIGEST_LENGTH];
    CC_SHA256(b->data, (CC_LONG)b->size, hash);
    for (size_t i = 0; i < sizeof(hash); ++i)
        printf("%02x", hash[i]);
}

static SpResult Restore(Session *s, SpSave *save)
{
    for (size_t i = 0; i < save->inputs.size; ++i) {
        if (!Advance(s, save->inputs.data[i]))
            return SP_DIVERGED;
        SpCheckpointRequested();
    }
    SpBuffer state = {0};
    SpCapture(&state, s->mission, &s->player);
    int match = !state.failed && state.size == save->state.size &&
                !memcmp(state.data, save->state.data, state.size);
    SpClear(&state);
    return match ? SP_OK : SP_DIVERGED;
}

static SpResult Run(Session *s, const char *home, SpSave *save, const char *route,
                    unsigned checkpoint, int publish)
{
    SpHost *host = s->mission->world->host;
    /* The end of map initialization is tick zero. Some presentation
       threads resume on tick one, so this is their only waiting frame. */
    SpSyncLinks(host);
    SpFrame *opening = SpFreeze(host);
    if (!opening)
        return SP_IO;
    Events(opening, s);
    free(opening);
    int openingRequest = SpCheckpointRequested() && !save->state.size;
    if (save->state.size) {
        SpResult r = Restore(s, save);
        if (r != SP_OK)
            return r;
        printf("restored %u\n", host->state.tick);
    }
    if (publish && (checkpoint == UINT32_MAX || (!checkpoint && openingRequest))) {
        unsigned waits = SpCapture(&save->state, s->mission, &s->player);
        SpResult r = SpPublish(home, save);
        if (r != SP_OK)
            return r;
        printf("saved 0 %u\n", waits);
    }
    for (; *route; ++route) {
        if (*route == '|') {
            host->state.paused = 1;
            int ok = SpAdvance(host, SP_TICK_MS, Step, Events, s);
            host->state.paused = 0;
            if (!ok)
                return SP_DIVERGED;
            continue;
        }
        if (!Advance(s, *route))
            return SP_DIVERGED;
        SpBytes(&save->inputs, route, 1);
        int requested = SpCheckpointRequested();
        save->state.size = 0;
        unsigned waits = SpCapture(&save->state, s->mission, &s->player);
        if (save->state.failed || save->inputs.failed || save->inputs.size != host->state.tick)
            return SP_IO;
        printf("frame %u %u %s ", host->state.tick, waits, s->mission->stop ? "stopped" : "live");
        Digest(&save->state);
        putchar(' ');
        Digest(&s->events);
        putchar('\n');
        if (s->profile) {
            int outcome = SpMissionOutcome();
            SpPresentation *d = &s->mission->display;
            if (outcome) {
                printf("outcome %s %s\n", outcome > 0 ? "success" : "failure",
                       outcome > 0 ? SpMissionDestination() : "-");
                break;
            }
            if (d->transition && (!*d->movie || *route == 'k')) {
                printf("outcome transition %s\n", *d->nextMap ? d->nextMap : "-");
                break;
            }
        }
        if (publish && (host->state.tick == checkpoint || (!checkpoint && requested))) {
            SpResult r = SpPublish(home, save);
            if (r != SP_OK)
                return r;
            printf("saved %u %u\n", host->state.tick, waits);
        }
    }
    return SP_OK;
}

/* The trusted local driver supplies the archive identity and a catalogue
   independently of the checkpoint. A '-' route requests validation only. */
int SpCheckpointWorker(const void *bsp, size_t length)
{
    int collision = bsp != NULL;
    if (bsp) {
        if (!NavHeader(bsp, length))
            return 2;
        const dheader_t *map = bsp;
        size_t bytes = map->lumps[38].filelen;
        const byte *paths = bytes ? (const byte *)bsp + map->lumps[38].fileofs : NULL;
        if (!SpBindActorSave(paths, bytes, NavCollision, SpCaptureObstacles))
            return 2;
    }
    const char *home = getenv("COD2_CAMPAIGN_HOME");
    char line[MAX_TICKS+128], route[MAX_TICKS+1], mode[16], script[64];
    SpSave save = {0};
    unsigned skill, checkpoint;
    if (!home || home[0] != '/' || !fgets(line, sizeof(line), stdin) ||
        sscanf(line, "%47[a-z0-9_-] %15s %u %u %72000s", save.map, mode, &skill, &checkpoint, route) != 5 ||
        fread(save.content, 1, SP_CONTENT_BYTES, stdin) != SP_CONTENT_BYTES)
        return 2;
    if (!strcmp(route, "-"))
        route[0] = 0;
    for (const char *key = route; *key; ++key)
        if (*key != '|' && !strchr(keys, *key))
            return 2;
    int recover = !strcmp(mode, "recover");
    if (recover && (*route || checkpoint))
        return 2;
    int profile = recover || !strcmp(mode, "profile");
    int load = profile || !strcmp(mode, "load") || !strcmp(mode, "previous") || !strcmp(mode, "continue");
    int publish = profile || !strcmp(mode, "save") || !strcmp(mode, "continue");
    if (checkpoint == UINT32_MAX && load) return 2;
    if (!load && !publish && strcmp(mode, "run"))
        return 2;
    SpResult r = SP_OK;
    if (load) {
        r = SpReadSave(home, recover || !strcmp(mode, "previous"), save.map, save.content, &save);
        if (r != SP_OK)
            goto done;
        if (save.progress.size != (profile ? SP_PROGRESS_BYTES : 4) ||
            (!profile && !save.state.size) || (skill = SpWord(save.progress.data)) > 3 ||
            save.inputs.size > MAX_TICKS - strlen(route) ||
            (save.state.size && (save.state.size < 4 || SpWord(save.state.data) != save.inputs.size))) {
            r = SP_DAMAGED;
            goto done;
        }
        for (size_t i = 0; i < save.inputs.size; ++i)
            if (!save.inputs.data[i] || !strchr(keys, save.inputs.data[i])) {
                r = SP_DAMAGED;
                goto done;
            }
    } else
        SpNumber(&save.progress, skill);
    snprintf(script, sizeof(script), "maps/%s", save.map);
    unsigned char settings[60];
    if (profile && fread(settings, 1, sizeof(settings), stdin) != sizeof(settings)) {
        r = SP_DAMAGED;
        goto done;
    }
    if (!SpConfigureSave(skill, profile ? settings : NULL)) {
        r = SP_DAMAGED;
        goto done;
    }
    Session session = {.collision = collision, .profile = profile};
    session.mission = SpMissionStart(script);
    if (!session.mission) {
        r = SP_DIVERGED;
        goto done;
    }
    if (collision)
        BG_RegisterDvars();
    SpPlayerInit(&session.player, session.mission->world);
    session.mission->world->host->context = &session;
    r = Run(&session, home, &save, route, checkpoint, publish && !recover);
    if (recover && r == SP_OK)
        r = SpRecover(home, &save);
    SpClear(&session.events);
    SpMissionFinish();
done:
    SpDiscard(&save);
    if (r != SP_OK)
        fprintf(stderr, "%s\n", SpMessage(r));
    return r == SP_OK ? 0 : 2;
}
