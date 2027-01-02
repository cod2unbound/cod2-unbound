/* Launcher entry point. The same lock covers all clients, including the
   return to the menu after a failed replay. Status never takes that lock. */
#include "files.h"
#include "records.h"
#include "status.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifndef _WIN32
#include <signal.h>
#endif

typedef struct {
    const char *client, *data, *output, *action;
    int skill, mission;
    int64_t revision;
    SpPath home, script;
} Request;

static int Number(const char *s, int64_t max, int64_t *value)
{
    if (!*s) return 0;
    int64_t n = 0;
    for (; *s; ++s) {
        int d = *s - '0';
        if (d < 0 || d > 9 || d > max || n > (max-d)/10) return 0;
        n = n*10 + d;
    }
    *value = n;
    return 1;
}

static int Parse(Request *r, int argc, char **argv)
{
    r->skill = r->mission = r->revision = -1;
    for (int i = 1; i < argc; ++i) {
        const char *key = argv[i];
        if (!strcmp(key, "--menu") && !r->action) { r->action = "menu"; continue; }
        if (++i == argc || !*argv[i]) return 0;
        const char *v = argv[i];
        int64_t n;
        if (!strcmp(key, "--client") && !r->client) r->client = v;
        else if (!strcmp(key, "--data") && !r->data) r->data = v;
        else if (!strcmp(key, "--output") && !r->output) r->output = v;
        else if (!strcmp(key, "--campaign") && !r->action && strcmp(v, "menu")) r->action = v;
        else if (!strcmp(key, "--skill") && r->skill == -1 && Number(v, 3, &n)) r->skill = (int)n;
        else if (!strcmp(key, "--mission") && r->mission == -1 && Number(v, SP_CHOICES-1, &n)) r->mission = (int)n;
        else if (!strcmp(key, "--replace") && r->revision < 0 && Number(v, INT64_MAX, &n)) r->revision = n;
        else return 0;
    }
    if (!r->client || !r->data || !r->output || !SpJoin(r->home, r->output, "window-profile")) return 0;
    if (!r->action) r->action = "menu";
    int select = !strcmp(r->action, "select"), start = select || !strcmp(r->action, "new");
    if (select != (r->mission >= 0) || start != (r->skill >= 0) || (!start && r->revision >= 0)) return 0;
    if (!start && strcmp(r->action, "continue") && strcmp(r->action, "menu") && strcmp(r->action, "status")) return 0;
    const char *base = argv[0];
    for (const char *p = base; *p; ++p) if (*p == '/' || *p == '\\') base = p+1;
    int len = snprintf(r->script, SP_PATH, "%.*sfight.gsc", (int)(base-argv[0]), argv[0]);
    return base != argv[0] && len > 0 && len < SP_PATH;
}

static const char *Inspect(SpInstall *game, const Request *r, const char **reason)
{
    SpPath main, file;
    if (!SpJoin(main, r->data, "main")) return "unavailable";
    SpPackName names[SP_PACKS];
    unsigned numbered;
    int english;
    int packs = SpListPacks(main, names, &numbered, &english);
    if (packs < 0) return "unavailable";
    if (!packs || numbered < 16) return "missing";
    for (unsigned i = 1; i < numbered; ++i) {
        if (!strcmp(names[i-1].key, names[i].key)) {
            *reason = "Two campaign archives have the same name apart from capitalization.";
            return "unavailable";
        }
    }
    for (unsigned i = 0; i < 16; ++i) {
        char name[16];
        snprintf(name, sizeof(name), "iw_%02u.iwd", i);
        if (strcmp(names[i].key, name)) return "missing";
        if (!SpJoin(file, main, names[i].file) || !SpRegular(file)) return "unavailable";
    }
    if (!SpRoots(r->data, r->output) || !SpExecutable(r->client) || !SpRegular(r->script) ||
        !SpInspect(game, main)) return "unavailable";
    int folder = SpEnsureDirectory(r->home);
    if (folder == 1) return NULL;
    if (folder < 0) return "damaged";
    *reason = "Could not create or open the campaign profile folder.";
    return "unavailable";
}

static int Status(const SpInstall *game, const Request *r, const char *error)
{
    SpBuffer reply = {0};
    if (!error) {
        SpProfile p = SpProfileAt(game, r->home);
        int64_t stamp = 0;
        if ((SpCanContinue(&p) && !SpStamp(r->home, &stamp)) || !SpStatus(&reply, game, &p, stamp)) {
            SpClear(&reply);
            error = "unavailable";
        }
    }
    if (error) SpStatusState(&reply, error);
    int ok = !reply.failed && fwrite(reply.data, 1, reply.size, stdout) == reply.size;
    SpClear(&reply);
    return ok ? 0 : 2;
}

static int Prepare(void)
{
#ifdef __APPLE__
    const char *cache = getenv("COD2_MAC_SHADER_CACHE");
    if (!cache || !*cache || getenv("COD2_MAC_APPROXIMATE_SHADERS")) return 0;
#endif
    const char *clear[] = {
        "KEYS", "RECORD", "LOADOUT", "SKIP", "TRAINING", "RESUME", "SESSION", "VEHICLE_CHECK",
        "DRIVE", "ROUTE", "SPARSE", "HEADLESS", "PLAY_ERRORS", "PROTECT_SQUAD", "DRIVE_SEED",
        "TRACE", "VARIABLES", "WAITS", "WALK", "FAILURE_CHOICE", "SHOT_RAY", "SENSITIVITY",
        "M_PITCH", "SND_VOLUME", "CG_SUBTITLES", "REDUCED"
    };
    for (unsigned i = 0; i < sizeof(clear)/sizeof(*clear); ++i) {
        char name[64];
        snprintf(name, sizeof(name), "COD2_CAMPAIGN_%s", clear[i]);
        if (!SpEnv(name, NULL)) return 0;
    }
    return SpEnv("COD2X_TEST_SERVICE_URL", "http://127.0.0.1:9") &&
           SpEnv("COD2X_TEST_UPDATER_ADDRESS", "127.0.0.1:9") &&
           SpEnv("COD2X_TEST_UPDATER_URL", "http://127.0.0.1:9/api/updater/check") &&
           SpEnv("COD2_CAMPAIGN_SLOTS", "1");
}

typedef struct {
    int stage, credits, error;
    SpPath loading;
} Launch;

static int StageHome(const Request *r, const SpInstall *game, const SpProfile *p,
                     const Launch *launch, const char *run)
{
    SpPath dir, path;
    static const char prefs[] = "codkey=000000000000000086D3\n";
    int menu = launch->stage < 0;
    const char *map = menu ? "moscow" : game->stages.order.stages[launch->stage].name;
    char skill[] = {(char)('0' + (menu || launch->credits ? 1 : p->progress.skill)), 0};
    return SpJoin(dir, run, ".cod2") && SpDirectory(dir) && SpJoin(path, dir, "preferences") &&
           SpWriteLocal(path, prefs, sizeof(prefs)-1) &&
           SpEnv("HOME", run) && SpEnv("CFFIXED_USER_HOME", run) && SpEnv("COD2_CAMPAIGN_HOME", run) &&
           SpEnv("COD2_CAMPAIGN_MAP", map) && SpEnv("COD2_CAMPAIGN_SKILL", skill) &&
           SpEnv("COD2_CAMPAIGN_MENU", menu ? "1" : NULL) &&
           SpEnv("COD2_CAMPAIGN_PROFILE", menu || launch->credits ? NULL : r->home) &&
           SpEnv("COD2_CAMPAIGN_CREDITS", launch->credits ? "1" : NULL) &&
           SpEnv("COD2_CAMPAIGN_READ_SLOT", *launch->loading ? launch->loading : NULL) &&
           SpEnv("COD2_CAMPAIGN_LOAD_ERROR", launch->error ? "1" : NULL);
}

static int Slot(SpSlot *slot, SpPath path, const SpInstall *game, const char *home, unsigned n)
{
    char name[] = "slot-1";
    name[5] += n;
    slot->profile.state = SP_IO;
    if (!SpJoin(path, home, name) || !SpDirectory(path)) return 0;
    slot->profile = SpProfileAt(game, path);
    SpProfile *p = &slot->profile;
    int64_t stamp;
    if (!SpCanContinue(p) || !p->tick || SpButton(&game->menu, p->progress.stage, 0) < 0) return 0;
    if (!SpStamp(path, &stamp)) { p->state = SP_IO; return 0; }
    slot->seconds = stamp/1000000000;
    return 1;
}

static int Catalogue(SpInstall *game, const Request *r)
{
    SpBuffer source = {0};
    int ok = SpLocalFile(r->script, &source, 4*SP_MIB) == 1 &&
             SpCatalogue(&game->scripts, &game->stock, source.data, source.size);
    SpClear(&source);
    return ok;
}

static int Client(SpInstall *game, const Request *r, const Launch *launch, SpPath run)
{
    SpSlot slots[SP_SLOTS] = {0};
    SpPath path;
    for (unsigned i = 0; i < SP_SLOTS; ++i) Slot(slots+i, path, game, r->home, i);
    SpProfile p = SpProfileAt(game, *launch->loading ? launch->loading : r->home);
    SpBuffer packet = {0};
    int rc = 2;
    if ((launch->stage < 0 || game->scripts.size || Catalogue(game, r)) &&
        SpPacket(&packet, game, &p, slots, launch->stage, launch->credits) &&
        SpNewRun(run, r->output) && SpMarkRun(run) && StageHome(r, game, &p, launch, run)) {
        fprintf(stderr, "Campaign output %s\n", run);
        rc = SpRun(r->client, r->data, run, &packet);
    }
    SpClear(&packet);
    return rc;
}

static int Choose(const SpInstall *game, const Request *r, Launch *next, const char *line)
{
    SpProfile p = SpProfileAt(game, r->home);
    if (!strcmp(line, "credits")) {
        next->stage = SP_CREDITS;
        next->credits = 1;
        return 1;
    }
    if (!strncmp(line, "load ", 5) && strlen(line+5) == 1 && line[5] >= '1' && line[5] <= '4') {
        SpSlot slot = {0};
        if (!Slot(&slot, next->loading, game, r->home, line[5]-'1')) return 0;
        if (SpUnreadable(p.state)) {
            if (SpArchiveCurrent(r->home) != SP_OK) return 0;
        } else if (p.state != SP_OK && p.state != SP_MISSING) return 0;
        next->stage = slot.profile.progress.stage;
        return 1;
    }
    unsigned stage = p.progress.stage, skill = p.progress.skill;
    int64_t value;
    if (!strcmp(line, "continue")) {
        if (!SpCanContinue(&p)) return 0;
        next->stage = stage;
        return 1;
    } else if (!strcmp(line, "restart")) {
        if (!SpCanContinue(&p)) return 0;
    } else if (!strncmp(line, "new ", 4) && strlen(line+4) == 1 && Number(line+4, 3, &value)) {
        stage = 0;
        skill = value;
    } else if (!strncmp(line, "difficulty ", 11) && strlen(line+11) == 1 && Number(line+11, 3, &value)) {
        if (!SpCanContinue(&p) || !game->stages.order.stages[stage].level) return 0;
        skill = value;
    } else if (!strncmp(line, "select ", 7)) {
        char index[3] = {0};
        size_t n = strspn(line+7, "0123456789");
        if (!n || n > 2 || line[7+n] != ' ' || strlen(line+8+n) != 1) return 0;
        memcpy(index, line+7, n);
        if (!Number(index, SP_CHOICES-1, &value)) return 0;
        stage = game->menu.choices[value].target;
        if (!Number(line+8+n, 3, &value)) return 0;
        skill = value;
    } else return 0;
    next->stage = stage;
    return SpStartStage(game, r->home, &p, stage, skill);
}

static int Advance(const SpInstall *game, const Request *r, Launch *next, const Launch *prior, char *line)
{
    char *space = strchr(line, ' ');
    int64_t skill;
    if (!space || space == line || !Number(space+1, 3, &skill) || prior->stage < 0) return 0;
    *space = 0;
    if (prior->credits) return 1;
    SpProfile p = SpProfileAt(game, r->home);
    if (!SpCompleteStage(game, r->home, &p, prior->stage, line, skill)) return 0;
    if (!p.progress.finished) next->stage = p.progress.stage;
    return 1;
}

static int Handoff(const SpInstall *game, const Request *r, Launch *launch, int rc, const char *run)
{
    Launch prior = *launch;
    *launch = (Launch){.stage = -1};
    if (rc == 22) return 1;
    if (rc == 26) { launch->error = 1; return 1; }
    if (rc == 20 || rc == 23)
        return Choose(game, r, launch, prior.credits ? "credits" : rc == 20 ? "continue" : "restart");
    SpPath path;
    SpBuffer input = {0};
    int ok = 0;
    if (SpJoin(path, run, rc == 21 ? "next-stage" : "selection") &&
        SpLocalFile(path, &input, 128) == 1 && !memchr(input.data, 0, input.size)) {
        char *line = (char *)input.data;
        while (input.size && strchr(" \r\n\t", line[input.size-1])) line[--input.size] = 0;
        line += strspn(line, " \r\n\t");
        ok = rc == 21 ? Advance(game, r, launch, &prior, line) : Choose(game, r, launch, line);
    }
    SpClear(&input);
    return ok;
}

static int Play(SpInstall *game, const Request *r)
{
    if (!Prepare()) return 2;
    SpCollectRuns(r->output);
    if (!SpOptions(r->home, NULL)) fputs("Ignoring invalid campaign options.\n", stderr);
    Launch launch = {.stage = -1};
    if (r->skill >= 0) {
        SpProfile p = SpProfileAt(game, r->home);
        int64_t revision = -1;
        if (SpCanContinue(&p) && p.tick && !SpStamp(r->home, &revision)) return 2;
        if (revision != r->revision) return 27;
        launch.stage = r->mission < 0 ? 0 : game->menu.choices[r->mission].target;
        if (!SpStartStage(game, r->home, &p, launch.stage, r->skill)) return 2;
    } else if (!strcmp(r->action, "continue") && !Choose(game, r, &launch, "continue")) return 2;
    for (;;) {
        SpPath run;
        int rc = Client(game, r, &launch, run);
        int clean = rc >= 20 && rc <= 24;
        if (!rc || clean) {
            if (!SpOptions(r->home, run)) {
                clean = 0;
                fputs("Could not save campaign options.\n", stderr);
            }
        } else if (rc != 26 || launch.stage < 0 || launch.credits) return rc;
        if (!rc) return 0;
        if (!Handoff(game, r, &launch, rc, run)) return 2;
        if (clean) SpRetireRun(run);
    }
}

static int Controller(int argc, char **argv)
{
    Request r = {0};
    if (!Parse(&r, argc, argv)) {
        fputs("Invalid campaign launch arguments.\n", stderr);
        return 2;
    }
    SpInstall game = {0};
    const char *reason = NULL;
    const char *error = Inspect(&game, &r, &reason);
    int rc = 2;
    if (!strcmp(r.action, "status")) rc = Status(&game, &r, error);
    else if (!error) {
        SpLock lock;
        int held = SpLockProfile(&lock, r.home);
        if (held < 0) reason = "Could not open the campaign profile lock.";
        if (!held) rc = 28;
        if (held > 0) {
            char handle[32];
            snprintf(handle, sizeof(handle), "%llu", (unsigned long long)(uintptr_t)lock.handle);
            if (SpEnv("COD2_CAMPAIGN_LOCK", handle)) rc = Play(&game, &r);
            SpUnlockProfile(&lock);
        }
    }
    SpCloseInstall(&game);
    if (reason) fprintf(stderr, "%s\n", reason);
    else if (rc == 28) fputs("The campaign is already running.\n", stderr);
    else if (rc == 27) fputs("The campaign checkpoint has changed.\n", stderr);
    else if (rc && error) fprintf(stderr, "Campaign setup failed (%s).\n", error);
    else if (rc) fprintf(stderr, "Campaign failed during %s (exit %d).\n", r.action, rc);
    return rc;
}

#ifdef _WIN32
int wmain(int argc, wchar_t **raw)
{
    SpPath args[16];
    char *argv[16];
    if (argc > 16) return 2;
    for (int i = 0; i < argc; ++i) {
        argv[i] = args[i];
        if (!SpUtf8(argv[i], raw[i])) return 2;
    }
    return Controller(argc, argv);
}
#else
int main(int argc, char **argv)
{
    /* A launcher may close its diagnostics pipe between missions. */
    if (signal(SIGPIPE, SIG_IGN) == SIG_ERR) return 2;
    return Controller(argc, argv);
}
#endif
