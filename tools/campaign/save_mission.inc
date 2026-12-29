/* Register the private mission tables here so the checkpoint code never
   needs to duplicate the mission layout or export pointers into its arena. */
#include "save_state.h"
static unsigned saveSkill = 1;
static int saving, checkpointRequested, outcome;
static const unsigned char *profileSettings;
static const char *destination;

int SpConfigureSave(unsigned skill, const unsigned char *settings)
{
    if (skill > 3 || host.entities)
        return 0;
    profileSettings = settings;
    saveSkill = skill;
    saving = 1;
    return 1;
}

static int RegisterSkill(void)
{
    static const char *const names[] = {"easy", "medium", "hard", "fu"};
    static const char *const digits[] = {"0", "1", "2", "3"};
    if (!saving)
        return 1;
    mission.difficulty = names[saveSkill];
    FindSetting("g_gameskill", 1)->value = digits[saveSkill];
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
    return saveSkill;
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

static void RequestCheckpoint(void)
{
    if (!saving)
        Stop("function savegame");
    checkpointRequested = 1;
}

int SpCheckpointRequested(void)
{
    int requested = checkpointRequested;
    checkpointRequested = 0;
    return requested;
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
    } else if (!strcmp(field->type, "resource,tick,origin,forward,up[]")) {
        SpNumber(out, m->effectCount);
        for (unsigned i = 0; i < m->effectCount; ++i) {
            SpNumber(out, m->effects[i].resource);
            SpNumber(out, m->effects[i].tick);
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

unsigned SpCaptureVM(SpBuffer *out)
{
    SpFields(out, &mission, spMissionFields, MissionArray);
    SpNumber(out, mission.messages);
    SpNumber(out, outcome);
    if (outcome > 0)
        SpString(out, destination);
    SpString(out, mission.live.stop);
    SpString(out, mission.live.hands);
    const SpMission *m = &mission.live;
    SpFields(out, &m->inventory, spInventoryFields, Weapons);
    SpFields(out, &m->display, spPresentationFields, DisplayField);
    SpNumber(out, m->display.skip);
    SpCaptureActors(out);
    return SpArchiveThreads(out);
}
