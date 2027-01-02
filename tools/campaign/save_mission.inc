/* Register the private mission tables here so the checkpoint code never
   needs to duplicate the mission layout or export pointers into its arena. */
#include "save_state.h"
#include "detail.h"
static unsigned saveSkill = 1;
static int saving, outcome;
static const char *lastRequest, *written, *prepared, *reportedFailure;
static unsigned failureTick;
static const unsigned char *profileSettings;
static const char *battleDetail;
static const char *destination;

int SpConfigureSave(unsigned skill, const unsigned char *settings, const char *detail)
{
    if (skill > 3 || host.entities || (detail && !SpDetailValid(detail)))
        return 0;
    profileSettings = settings;
    battleDetail = detail;
    saveSkill = skill;
    saving = 1;
    return 1;
}

static void RegisterSkill(void)
{
    static const char *const names[] = {"easy", "medium", "hard", "fu"};
    static const char *const digits[] = {"0", "1", "2", "3"};
    if (!saving)
        return;
    mission.difficulty = names[saveSkill];
    mission.live.display.skill = saveSkill;
    FindSetting("g_gameskill", 1)->value = digits[saveSkill];
    if (battleDetail)
        for (int i = 0; i < SP_DETAIL_COUNT; ++i)
            FindSetting(SpDetailKey(i), 1)->value = battleDetail[i] == '1' ? "1" : "0";
    if (profileSettings) {
        char key[24], value[51];
        for (int i = 0; i < 10; ++i) {
            snprintf(key, sizeof(key), "mis_%02d", i+1);
            snprintf(value, sizeof(value), "%u", profileSettings[i]);
            FindSetting(key, 1)->value = Copy(value);
        }
        memcpy(value, profileSettings+10, 50);
        value[50] = 0;
        FindSetting("mis_difficulty", 1)->value = Copy(value);
    }
}

static void MissionWon(void)
{
    if (!saving)
        Stop("function missionsuccess");
    if (Scr_GetNumParam()) {
        const char *name = Scr_GetString(0);
        if (!*name || strlen(name) >= SP_MAP_BYTES ||
            strspn(name, "abcdefghijklmnopqrstuvwxyz0123456789_-") != strlen(name)) {
            Stop("invalid mission destination");
            return;
        }
        destination = Copy(name);
    }
    outcome = 1;
}

static void MissionLost(void)
{
    if (!saving)
        Stop("function missionfailed");
    outcome = -1;
}

int SpMissionOutcome(void) { return outcome; }
const char *SpMissionDestination(void) { return destination ? destination : "-"; }

int SpCheckpointRequested(void)
{
    if (!mission.live.checkpoint || lastRequest == mission.live.checkpoint)
        return 0;
    lastRequest = mission.live.checkpoint;
    return 1;
}

int SpCheckpointStaged(void)
{
    if (mission.live.deferred != 1 || mission.live.checkpointTick != host.state.tick || !lastRequest)
        return 0;
    prepared = lastRequest;
    return 1;
}

static int CheckpointPrepared(void)
{
    return prepared && prepared == mission.live.checkpoint;
}

/* A request takes effect after publication, never during its own tick. */
void SpCheckpointCommitted(void)
{
    if (mission.live.checkpointTick == host.state.tick)
        written = lastRequest;
}

static int CheckpointSucceeded(void)
{
    return written && written == mission.live.checkpoint;
}

/* The script polls this both to confirm a request and to decide whether
   it may try another. A failed request must be seen as failed for the
   entire first poll tick. Later polls may retry. Never mark it committed.
   Replay follows the same branch from the recorded acknowledgement. */
static int CheckpointReady(void)
{
    if (CheckpointSucceeded() || CheckpointPrepared())
        return 1;
    if (!saving || !mission.live.checkpoint)
        return saving;
    if (lastRequest != mission.live.checkpoint || mission.live.checkpointTick == host.state.tick)
        return 0;
    if (reportedFailure != lastRequest) {
        reportedFailure = lastRequest;
        failureTick = host.state.tick;
    }
    return host.state.tick != failureTick;
}

static int MissionArray(SpBuffer *out, const void *obj, const SpField *field)
{
    const Mission *m = obj;
    if (!strcmp(field->type, "key,value,saved[]")) {
        SpNumber(out, m->variables);
        for (unsigned i = 0; i < m->variables; ++i) {
            SpString(out, m->settings[i].key);
            SpString(out, m->settings[i].value);
            SpNumber(out, m->settings[i].saved);
        }
    } else if (!strcmp(field->type, "kind,name[]")) {
        SpNumber(out, m->resources);
        for (unsigned i = 0; i < m->resources; ++i) {
            SpString(out, m->assets[i].kind);
            SpString(out, m->assets[i].name);
        }
    } else if (!strcmp(field->type, "resource,tick,owner,tag,origin,forward,up[]")) {
        SpNumber(out, m->effectCount);
        for (unsigned i = 0; i < m->effectCount && i < 2048; ++i) {
            SpNumber(out, m->effects[i].resource);
            SpNumber(out, m->effects[i].tick);
            SpNumber(out, m->effects[i].owner.slot);
            SpNumber(out, m->effects[i].owner.generation);
            SpString(out, m->effects[i].tag);
            SpWords(out, m->effects[i].vectors, 9);
        }
    } else
        return 0;
    return 1;
}

static int DisplayField(SpBuffer *out, const void *object, const SpField *field)
{
    const SpPresentation *d = object;
    if (!strcmp(field->type, "element[]")) {
        for (unsigned i = 0; i < SP_HUD; ++i)
            SpFields(out, d->hud+i, spHudFields, NULL);
    } else if (!strcmp(field->type, "objective[]")) {
        for (unsigned i = 0; i < SP_OBJECTIVES; ++i)
            SpFields(out, d->objectives+i, spObjectiveFields, NULL);
    } else if (!strcmp(field->type, "tracer[]")) {
        for (unsigned i = 0; i < SP_TRACERS && i < d->tracerCount; ++i)
            SpFields(out, d->tracers+i, spTracerFields, NULL);
    } else if (!strcmp(field->type, "rumble[]")) {
        for (int i = 0; i < SP_RUMBLES; ++i)
            if (d->rumbles[i].def) {
                SpNumber(out, i);
                SpFields(out, d->rumbles+i, spRumbleFields, NULL);
            }
        SpNumber(out, UINT32_MAX);
    } else if (!strcmp(field->type, "blend[]")) {
        for (int i = 0; i < SP_BLENDS; ++i)
            if (d->blends[i].source.generation) {
                SpNumber(out, i);
                SpFields(out, d->blends+i, spBlendFields, NULL);
            }
        SpNumber(out, UINT32_MAX);
    } else if (!strcmp(field->type, "sound[]")) {
        for (unsigned i = 0; i < SP_SOUNDS; ++i)
            SpFields(out, d->sounds+i, spSoundFields, NULL);
    } else
        return 0;
    return 1;
}

static int Weapons(SpBuffer *out, const void *object, const SpField *field)
{
    const SpInventory *inv = object;
    if (strcmp(field->type, "weapon[]") || inv->count < 0 || inv->count >= SP_WEAPONS)
        return 0;
    SpNumber(out, inv->count);
    for (int i = 1; i <= inv->count; ++i)
        SpFields(out, inv->items+i, spWeaponFields, NULL);
    return 1;
}

unsigned SpCaptureVM(SpBuffer *out, SpCaptureBrushes brushes)
{
    SpFields(out, &mission, spMissionFields, MissionArray);
    SpNumber(out, mission.messages);
    SpNumber(out, outcome);
    if (outcome > 0)
        SpString(out, destination);
    SpString(out, mission.live.stop);
    SpString(out, mission.live.hands);
    const SpMission *m = &mission.live;
    SpNumber(out, m->blocked);
    SpString(out, m->firstBlocked);
    for (unsigned i = 0; i < host.count; ++i)
        if (m->actors && m->actors[i]) {
            SpNumber(out, i);
            SpFields(out, m->actors[i], spCastFields, NULL);
        }
    SpNumber(out, UINT32_MAX);
    SpFields(out, &m->inventory, spInventoryFields, Weapons);
    SpFields(out, &m->display, spPresentationFields, DisplayField);
    SpCaptureActors(out, brushes);
    SpCaptureVehicles(out);
    return SpArchiveThreads(out);
}
