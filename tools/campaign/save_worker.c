#include "location.h"
/* One candidate mission per process, as for the normal script worker.
   A restore replays only the validated local controls. No file offset,
   string, script value or entity reference becomes a live engine pointer. */
#include "probe.h"
#include "save_input.h"
#include "collision.h"
#include "trace_counts.h"
#include "actor_vm.h"
#include "vehicle.h"
#include "calls_sound.h"
#include "save_worker.h"
#include "progress.h"
#include "tools/shadergen/sha256.h"

extern void BG_RegisterDvars(void);
extern clipMap_t cm;
enum { MAX_TICKS = 72000 };
static const char keys[] = ".wasdjlcpxekyn1234";
typedef struct {
    SpMission *mission;
    SpPlayer player;
    int collision, profile;
    SpBuffer events;
    unsigned char choices[10];
} Session;

static int Step(SpHost *host)
{
    Session *s = host->context;
    if (!CallsSoundStep(s->mission)) return 0;
    SpPlayer *p = &s->player;
    SpInventory *inv = &s->mission->inventory;
    SpVehicleInput(p->input.forward,p->input.right,p->input.buttons&1,p->input.use,p->input.pitch,p->input.yaw);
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

static void Controls(Session *s, unsigned char key)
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
}

/* The archive driver decodes the buttons. Replays use the same local
   choice numbers and never read a script response string from the save. */
static int Answer(Session *s, unsigned choice)
{
    if (!choice)
        return 1;
    SpPresentation *ui = &s->mission->display;
    static const char *names[] = {"invert_axis1", "invert_axis2", "moscow_skill", "moscow_difficulty"};
    static const char *replies[] = {"", "try_invert", "accept_normal", "yes", "no", "choose_skill"};
    unsigned menu = 0;
    while (menu < 4 && strcmp(ui->menu, names[menu]))
        ++menu;
    if (menu == 4 || choice > (menu == 3 ? 4 : 2))
        return 0;
    unsigned code = s->choices[2*menu + choice-1];
    if (menu < 2) {
        if (code != 1 && code != 2)
            return 0;
        if (code == 1)
            ui->inverted = !ui->inverted;
    } else if (menu == 2) {
        if (code != 3 && code != 4)
            return 0;
    } else {
        if (code < 5 || code > 8)
            return 0;
        ui->skill = code-5;
        code = 5;
    }
    snprintf(ui->reply, sizeof(ui->reply), "%s", replies[code]);
    return 1;
}

static int Advance(Session *s)
{
    return SpAdvance(s->mission->world->host, SP_TICK_MS, Step, Events, s) && !s->events.failed;
}

static void Digest(const SpBuffer *b)
{
    char hash[65];
    Sha256_Hex(b->data, b->size, hash);
    fputs(hash, stdout);
}

static SpResult Restore(Session *s, SpSave *save, int *pending)
{
    unsigned ticks = SpWord(save->state.data);
    for (unsigned i = 1; i <= ticks; ++i) {
        SpLocalInput command;
        if (SpReadInput(&save->inputs, i, &command) != SP_OK ||
            command.selected || (command.committed && !*pending) || !Answer(s, command.reply))
            return SP_DAMAGED;
        /* A headless worker has no mixer. A recorded voice delay here is
           not a possible input from this host. */
        for (unsigned slot = 0; slot < SP_SOUNDS; ++slot)
            if (command.soundTicks[slot]) return SP_DAMAGED;
        /* Replay successful script saves without republishing old files. */
        if (command.committed == 2 && !SpCheckpointStaged()) return SP_DIVERGED;
        if (command.committed == 1) SpCheckpointCommitted();
        s->player.input = command.input;
        if (!Advance(s))
            return SP_DIVERGED;
        *pending = SpCheckpointRequested();
        if (*pending && s->collision) SpClearTraceCounts(SpTraceCounts(),&cm);
    }
    if (!*pending && s->collision) SpClearTraceCounts(SpTraceCounts(),&cm);
    return SpVerifyCheckpoint(save, s->mission, &s->player);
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
    int openingRequest = SpCheckpointRequested(), committed = 0;
    if (s->collision) SpClearTraceCounts(SpTraceCounts(),&cm);
    if (save->state.size) {
        SpResult r = Restore(s, save, &openingRequest);
        if (r != SP_OK)
            return r;
        committed = openingRequest;
        printf("restored %u\n", host->state.tick);
    } else if (publish && !checkpoint && openingRequest && s->mission->deferred == 1) {
        SpResult r = SpStageCheckpoint(save,s->mission,&s->player);
        if (r != SP_OK) return r;
        committed = 2;
    } else if (publish && (checkpoint == UINT32_MAX || (!checkpoint && openingRequest))) {
        unsigned waits;
        SpResult r = SpFinishCheckpoint(home, save, s->mission, &s->player, &waits);
        if (r != SP_OK)
            return r;
        committed = openingRequest;
        printf("saved 0 %u\n", waits);
    }
    if (s->profile && *s->mission->display.menu)
        printf("prompt %s\n", s->mission->display.menu);
    for (; *route; ++route) {
        if (*route == '|') {
            host->state.paused = 1;
            int ok = SpAdvance(host, SP_TICK_MS, Step, Events, s);
            host->state.paused = 0;
            if (!ok)
                return SP_DIVERGED;
            continue;
        }
        Controls(s, *route);
        SpLocalInput input = {.input = s->player.input, .committed = committed};
        if (*route == 'y' || *route == 'n' || (*route >= '1' && *route <= '4')) {
            int digits = *route >= '1' && *route <= '4';
            if (digits != !strcmp(s->mission->display.menu, "moscow_difficulty"))
                return SP_CHOICE;
            input.reply = digits ? *route-'0' : *route == 'y' ? 1 : 2;
            if (!Answer(s, input.reply))
                return SP_CHOICE;
        }
        SpResult r = SpRecordInput(&save->inputs, host->state.tick+1, &input);
        if (r != SP_OK)
            return r;
        if (!Advance(s))
            return SP_DIVERGED;
        committed = 0;
        int requested = SpCheckpointRequested();
        int outcome = s->profile ? SpMissionOutcome() : 0;
        SpPresentation *d = &s->mission->display;
        int transition = s->profile && d->transition && (!*d->movie || *route == 'k');
        int writing = publish && !outcome && !transition &&
                      (host->state.tick == checkpoint || (!checkpoint && requested));
        if ((requested || writing) && s->collision) SpClearTraceCounts(SpTraceCounts(),&cm);
        unsigned waits;
        if (writing && !checkpoint && s->mission->deferred == 1) {
            r = SpStageCheckpoint(save,s->mission,&s->player);
            if (r != SP_OK) return r;
            committed = 2;
            writing = 0;
        }
        if (writing) {
            r = SpFinishCheckpoint(home, save, s->mission, &s->player, &waits);
            if (r != SP_OK)
                return r;
            committed = requested;
        } else {
            save->state.size = 0;
            waits = SpCapture(&save->state, s->mission, &s->player);
            if (save->state.failed)
                return SP_IO;
        }
        printf("frame %u %u %s ", host->state.tick, waits, s->mission->stop ? "stopped" : "live");
        Digest(&save->state);
        putchar(' ');
        Digest(&s->events);
        putchar('\n');
        if (outcome) {
            printf("difficulty %d\n", d->skill);
            printf("outcome %s %s\n", outcome > 0 ? "success" : "failure",
                   outcome > 0 ? SpMissionDestination() : "-");
            break;
        }
        if (transition) {
            printf("outcome transition %s\n", *d->nextMap ? d->nextMap : "-");
            break;
        }
        if (s->profile && *d->menu)
            printf("prompt %s\n", d->menu);
        if (writing)
            printf("saved %u %u\n", host->state.tick, waits);
    }
    return SP_OK;
}

/* The trusted local driver supplies the archive identity and a catalogue
   independently of the checkpoint. A '-' route requests validation only. */
int SpCheckpointWorker(const void *bsp, size_t length)
{
    int collision = bsp != NULL;
    if (bsp && !SpCampaignActors(bsp, length, NavCollision))
        return 2;
    const char *home = SpPathEnv("COD2_CAMPAIGN_HOME");
    char line[MAX_TICKS+128], route[MAX_TICKS+1], mode[16], script[64];
    SpSave save = {0};
    unsigned skill, checkpoint;
    if (!SpAbsolute(home) || !fgets(line, sizeof(line), stdin) ||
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
        if ((profile ? !SpProfileProgress(&save.progress) : save.progress.size != 4) ||
            (!profile && !save.state.size) || (skill = SpWord(save.progress.data)) > 3 ||
            (save.state.size && (SpCheckInputs(&save) != SP_OK ||
                                 SpWord(save.state.data) > MAX_TICKS - strlen(route)))) {
            r = SP_DAMAGED;
            goto done;
        }
    } else
        SpNumber(&save.progress, skill);
    snprintf(script, sizeof(script), "maps/%s", save.map);
    unsigned char settings[70];
    if (profile && fread(settings, 1, sizeof(settings), stdin) != sizeof(settings)) {
        r = SP_DAMAGED;
        goto done;
    }
    if (!SpConfigureSave(skill, profile ? settings : NULL, SpSavedDetail(&save.progress))) {
        r = SP_DAMAGED;
        goto done;
    }
    Session session = {.collision = collision, .profile = profile};
    if (profile)
        memcpy(session.choices, settings+60, sizeof(session.choices));
    if (collision) {
        SpSetLineTrace(SpLine);
        SpSetMaskedLine(SpLineMask);
    }
    session.mission = SpMissionStart(script,collision ? SpContactBrush : NULL);
    if (!session.mission) {
        r = SP_DIVERGED;
        goto done;
    }
    if (collision) BG_RegisterDvars();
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

#ifdef SP_BROWSER
#include "browser/session.inc"
#endif
