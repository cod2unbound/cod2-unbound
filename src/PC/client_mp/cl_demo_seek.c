/* See cl_demo_seek.h. */
#include "common_types.h"
#if COD2_RECONCILED && !defined(DEDICATED)
#include "imports.h"
#include "cod2_feature_config.h"
#include "headers/PC/cgame_mp/cg_local.h"
#include "PC/qcommon/demo_facts.h"
#include "cl_demo_control.h"
#include "cl_demo_places.h"
#if defined(COD2_CODX_147) && COD2_CODX_147
#include "PC/qcommon/cod2x_data147.h"
#endif
#include "cl_demo_seek.h"
#include "PC/cgame_mp/cg_demo_bar.h"

#include <limits.h>
#include <stdlib.h>
#include <string.h>

extern clientConnection_t clientConnections[1];
extern clientActive_t clients[1];
extern clientStatic_t cls;
extern LegacyHacks *legacyHacks;
extern Bool r_skipScene;
extern int msg_unpackByTable;

extern int Cmd_Argc(void);
extern char *Cmd_Argv(int arg);
extern void Cmd_AddCommand(const char *name, void (*command)(void));
extern void Cmd_RemoveCommand(const char *name);
extern void Com_Printf(const char *fmt, ...);
extern int Sys_Milliseconds(void);
extern int I_stricmp(const char *a, const char *b);
extern void I_strncpyz(char *dest, const char *src, int destsize);
extern int FS_FOpenFileRead(const char *filename, fileHandle_t *file, qboolean uniqueFILE);
extern void FS_FCloseFile(fileHandle_t f);
extern int FS_Read(void *buffer, int len, fileHandle_t f);
extern int FS_Seek(fileHandle_t f, long int offset, int origin);
extern int FS_FTell(fileHandle_t f);
extern const dvar_t *Dvar_FindVar(const char *name);
extern const char *Dvar_GetVariantString(const char *name);
extern const char *Dvar_DisplayableLatchedValue(const dvar_t *dvar);
extern Bool Dvar_HasLatchedValue(const dvar_t *dvar);
extern void Dvar_SetFromStringByName(const char *name, const char *value);
extern const dvar_t *Dvar_SetFromStringByNameFromSource(const char *name, const char *value, DvarSetSource source);
extern void CL_ReadDemoMessage(void);
extern void CL_ClearConfigStringParts(void);
extern void CL_SystemInfoChanged(void);
extern void CL_ResetSkeletonCache(int val);
extern void CL_SetADS(int ads);
extern snd_alias_t *CL_PickSoundAlias(const char *aliasname);
extern void CG_ProcessSnapshots(void);
extern qboolean CG_DrawActiveFrame(int serverTime, DemoType demoType, CubemapShot cubemapShot, int cubemapSize,
                                   qboolean renderScreen);
extern void CG_SafeDObjFree(int entNum);
extern void CG_InitLocalEntities(void);
extern void CG_ResetLowHealthOverlay(void);
extern void CG_StepHealthDisplay(void);
extern void CG_InitMarkPolys(void);
extern void CG_ImpactMark(MaterialHandle material, const vec_t *origin, const vec_t *dir, float orientation,
                          const vec_t *color, float radius);
extern void CG_ParseCodinfo(void);
extern void CG_ParseFog(void);
extern void CG_PlaySmokeGrenadesAtTime(int gametime);
extern void CG_StartAmbient(void);
extern void Com_ClientDObjClearAllSkel(void);
extern void Con_ClearNotify(void);
extern void Con_ClearSubtitles(void);
extern void FX_FreeActive(void);
extern void R_ResetShadowCookies(void);
extern void SND_StopSounds(snd_stopsounds_arg_t which);
extern void SND_PlayMusicAlias(const snd_alias_t *pAlias, snd_alias_system_t system);
extern void XAnimClearTree(XAnimTree *tree);
#if COD2_FEATURE_RUMBLE
extern void CG_StopAllRumbles(void);
#endif
#if defined(COD2_CODX) && COD2_CODX
extern int Cod2x_SetClientDvar(const char *name, const char *value);
#endif

enum {
    FRAMES_MSEC = 30000,     /* how long before the target the game module's frames run: they move the players' legs */
    QUIET_STEP_MSEC = 50,    /* one of those frames, until */
    EFFECTS_MSEC = 5000,     /* how long before the target effects, marks and kill lines come back */
    STEP_MSEC = 8,           /* about a drawn frame; 50 put a weapon's animation 90 ms ahead at a round's start */
    FIRST_SLICE_MSEC = 300,  /* a jump longer than this lets the window live and shows how far it is */
    NEXT_SLICE_MSEC = 100,
    FACTS_MESSAGES = 50,     /* read between two looks at the clock */
    FACTS_SLICE_MSEC = 3,    /* a frame */
    FACTS_WAIT_MSEC = COD2_HOSTED ? 100 : 5000,  /* the longest a jump waits; reading goes on in the frames after it */
    PLACES_MSEC = 30000,     /* between two kept places: reading that much takes an old computer 0.02 s */
    PLACE_AHEAD_MSEC = 1000, /* a place lies so far before the frames begin: two snapshots at the least */
    PLACES_BYTES = (COD2_HOSTED ? 24 : 64) << 20, /* all of them, with the first, the one being read and the marks */
    MARKS_SHOWN = 1024,      /* the game keeps no more */
    MOST_MARKS = 1 << 15,    /* noted for one map; then the older half goes */
    ROUND_START_MSEC = 3000, /* later than this in a round, "previous" means its own start */
    IDLE_SAMPLES = 32768,    /* a quarter second apart for over two hours, then every other one */
    MOST_DVARS = 4096
};

demoSeekStage_t cl_demoSeekStage;
int cl_demoSeekStepping;

/* The client and the game module at one place of the recording. The game module's part holds pointers into the
 * loaded map, so it is good only until that is loaded again. The first is kept after the map's first message, and
 * then one for about every half minute that is played or jumped over, as its difference from the first. What
 * the settings were goes with each; the first has none. */
typedef struct {
    int valid;
    int file;
    int time; /* of the first snapshot after the first place; not used in the others */
    char music[64];
    sndLevels_t levels;
    viewWeapon_t weapons[VIEW_WEAPONS];
#if defined(COD2_CODX_147) && COD2_CODX_147
    Cod2xDataState scriptData;
#endif
    int serverMessageSequence, serverCommandSequence, lastExecutedServerCommand;
    char serverCommands[128][1024];
    struct clSnapshot_t snap;
    int oldSnapServerTime, parseEntitiesNum, parseClientsNum, serverId;
    gameState_t gameState;
    clSnapshot_t snapshots[32];
    entityState_t parseEntities[2048];
    clientState_t parseClients[2048];
    cg_t cg;
    cgs_t cgs;
} demoPlace_t;

/* A setting the recording's server changed, and what it was before. */
typedef struct {
    int part;
    char *name, *value;
    char *saved;   /* as the player's file had it: the value that waits for a restart, if one does */
    int waits;
    char *changed; /* as the file would have it now; NULL: not noted. Anything else is the player's own change */
} demoDvar_t;

/* What CG_ImpactMark was given. A radius of 0: a new round took all marks away. */
typedef struct {
    int time; /* of the snapshot */
    MaterialHandle material;
    vec3_t origin, dir;
    vec4_t color;
    float orientation, radius;
} demoMark_t;

typedef struct {
    int time, phase;
} demoIdle_t;

static struct {
#if defined(COD2_CODX_147) && COD2_CODX_147
    char menuPath[COD2_OSPATH];
#endif
    char name[256]; /* the file; the connection keeps a shorter one */
    demoFacts_t *facts;
    fileHandle_t factsFile;
    int factsReady, factsFailed;
    int endFile; /* 0: the end the facts give */
    int endTold;

    demoPlace_t *start;
    demoPlaces_t places; /* of this map, after the start */
    demoPlace_t *place;  /* the one being kept or read */
    int refused;         /* the time of the last that found no room; trying costs as much as keeping */
    int newGame;

    demoIdle_t idle[IDLE_SAMPLES]; /* included in sizeof(seek) in the places budget */
    int idleSpacing;
    demoIdle_t resumeIdle;

    demoMark_t *marks; /* of this map, in the order they came, each once */
    int markCount, markCapacity;
    int marksFrom; /* those of earlier snapshots are here already */
    int marksAgain; /* they are being made from here */

    demoDvar_t *dvars;
    int dvarCount, dvarCapacity;

    int begun, skipped, frames;
    int part, target; /* server time of that map */
    int from, to, slice;
    int ambient;
    int returned; /* to a place, and the game module has not taken a snapshot since */
    char music[64]; /* what the recording plays at this moment */
} seek;

static void CL_DemoSeekGiveUp(void);

/* ---- What is in the recording ----------------------------------------------------------------------- */

static int CL_DemoFactsRead(void *context, void *buffer, int length)
{
    (void)context;
    return FS_Read(buffer, length, seek.factsFile);
}

#if defined(COD2_CODX_147) && COD2_CODX_147
void CL_DemoMenuPath(const char *path)
{
    I_strncpyz(seek.menuPath, path, sizeof(seek.menuPath));
}

#endif
void CL_DemoOpened(const char *name)
{
#if defined(COD2_CODX_147) && COD2_CODX_147
    seek.menuPath[0] = 0;
#endif
    I_strncpyz(seek.name, name, sizeof(seek.name));
}

/* Reads on for so long at most. Returns the facts when they are complete. */
static const demoFacts_t *CL_DemoReadFacts(int msec)
{
    const int end = Sys_Milliseconds() + msec;

    if (seek.factsReady)
        return seek.facts;
    if (seek.factsFailed)
        return NULL;

    if (!seek.facts) {
#if defined(COD2_CODX_147) && COD2_CODX_147
        if (seek.menuPath[0])
            seek.factsFile = FS_OpenMenuRecording(seek.menuPath);
        else
#endif
        FS_FOpenFileRead(seek.name, &seek.factsFile, 1);
        if (seek.factsFile)
            seek.facts = DemoFacts_Open(CL_DemoFactsRead, NULL);
        if (!seek.facts) {
            if (seek.factsFile)
                FS_FCloseFile(seek.factsFile);
            seek.factsFile = 0;
            seek.factsFailed = 1;
            return NULL;
        }
    }

    msg_unpackByTable = 1;
    do {
        if (!DemoFacts_Read(seek.facts, FACTS_MESSAGES)) {
            DemoFacts_Finish(seek.facts);
            FS_FCloseFile(seek.factsFile);
            seek.factsFile = 0;
            seek.factsReady = 1;
        }
    } while (!seek.factsReady && Sys_Milliseconds() - end < 0);
    msg_unpackByTable = 0;
    return seek.factsReady ? seek.facts : NULL;
}

void CL_DemoFactsFrame(void)
{
    /* Once begun they are read to the end, also when the bar has gone again: a slow computer needs longer. */
    if ((seek.facts || CL_DemoBarWantsFacts()) && !seek.factsReady)
        CL_DemoReadFacts(FACTS_SLICE_MSEC);
}

const void *CL_DemoFacts(void)
{
    return seek.factsReady ? seek.facts : NULL;
}

static int CL_DemoTime(int64_t time)
{
    return time < 0 ? 0 : time > INT_MAX ? INT_MAX : (int)time;
}

int CL_DemoLength(void)
{
    const demoFacts_t *facts = CL_DemoFacts();
    return facts && facts->partCount ? CL_DemoTime(facts->parts[facts->partCount - 1].end) : 0;
}

/* The map whose messages the file stands in. */
static int CL_DemoPart(void)
{
    const int file = FS_FTell(clientConnections[0].demofile);
    int part = 0;

    while (part + 1 < seek.facts->partCount && seek.facts->parts[part + 1].offset < file)
        ++part;
    return part;
}

int CL_DemoPosition(void)
{
    const demoFacts_t *facts = CL_DemoFacts();
    const demoPart_t *part;
    int64_t time;

    if (!facts || !facts->partCount || !clientConnections[0].demoplaying)
        return 0;
    part = &facts->parts[CL_DemoPart()];
    if (clientConnections[0].state != CA_ACTIVE)
        return CL_DemoTime(part->start);
    time = part->start + ((int64_t)clients[0].serverTime - part->serverTime);
    return CL_DemoTime(time < part->start ? part->start : time > part->end ? part->end : time);
}

/* Where the recording ends. When it stopped while another map loaded, that map has no picture, and loading it
 * again would lead to nothing: the end is the last picture before it. */
static int64_t CL_DemoEndOffset(const demoFacts_t *facts)
{
    int part = facts->partCount;

    while (part > 0 && facts->parts[part - 1].end <= facts->parts[part - 1].start)
        --part;
    return part > 0 && part < facts->partCount ? facts->parts[part].offset : facts->stopOffset;
}

/* No message follows that can be read and shown. */
static int CL_DemoAtEnd(void)
{
    const fileHandle_t demo = clientConnections[0].demofile;
    const demoFacts_t *facts = CL_DemoReadFacts(FACTS_SLICE_MSEC);
    const int file = FS_FTell(demo);
    int head[2]; /* number, length */
    int marker;

    if (seek.endFile && file >= seek.endFile)
        return 1;
    if (facts && facts->stop != DEMO_STOP_LIMIT)
        return file >= CL_DemoEndOffset(facts);

    /* The list is not there yet, or stopped at a limit of its own, and the recording goes on. */
    marker = FS_Read(head, sizeof(head), demo) != sizeof(head) || head[1] == -1;
    FS_Seek(demo, file, 2);
    return marker;
}

/* Once a control has been used, the last picture stays instead of the menu coming back. */
int CL_DemoHoldAtEnd(void)
{
    clientActive_t *cl = &clients[0];

    if (!cl_demoControl.active || clientConnections[0].isTimeDemo || !CL_DemoAtEnd())
        return 0;
    if (!seek.endTold) {
        seek.endTold = 1;
        if (seek.factsReady && (seek.facts->stop == DEMO_STOP_CUT || seek.facts->stop == DEMO_STOP_DAMAGED))
            Com_Printf("The recording cannot be read any further.\n");
    }
    cl_demoControl.ended = 1;
    cl_demoControl.targetTime = cl->snap.serverTime - 1;
    cl_demoControl.remainder = 0;
    cl_demoControl.pendingSteps = 0;
    cl->serverTime = cl->oldServerTime = cl->snap.serverTime - 1;
    return 1;
}

/* The server said goodbye. Untouched playback leaves with its message; here it is the recording's end. */
void CL_DemoServerLeft(void)
{
    seek.endFile = FS_FTell(clientConnections[0].demofile);
}

/* ---- Settings the server changed --------------------------------------------------------------------- */

static void CL_DemoFreeDvar(demoDvar_t *entry)
{
    free(entry->name);
    free(entry->value);
    free(entry->saved);
    free(entry->changed);
}

/* The recording's value still stands: the player has not chosen another one since. */
static int CL_DemoDvarStands(const demoDvar_t *entry, const char *now)
{
    return !entry->changed || strcmp(entry->changed, now) == 0;
}

/* What the setting is now becomes what it was before. */
static int CL_DemoTakeDvar(demoDvar_t *entry, const char *name, const dvar_t *dvar)
{
    demoDvar_t taken = { .part = entry->part, .waits = Dvar_HasLatchedValue(dvar) };

    taken.name = strdup(name);
    taken.value = strdup(Dvar_GetVariantString(name));
    taken.saved = strdup(Dvar_DisplayableLatchedValue(dvar));
    if (!taken.name || !taken.value || !taken.saved) {
        CL_DemoFreeDvar(&taken);
        return 0;
    }
    CL_DemoFreeDvar(entry);
    *entry = taken;
    return 1;
}

static demoDvar_t *CL_DemoFindDvar(const char *name)
{
    /* Counted here, not by the facts: they need not have been read yet. */
    const int part = seek.start ? seek.start->file : 0;

    for (int i = seek.dvarCount - 1; i >= 0 && seek.dvars[i].part == part; --i)
        if (I_stricmp(seek.dvars[i].name, name) == 0)
            return &seek.dvars[i];
    return NULL;
}

/* Before the recording changes a setting. */
void CL_DemoRememberDvar(const char *name)
{
    const dvar_t *dvar;
    demoDvar_t *entry;

    if (!clientConnections[0].demoplaying || !(dvar = Dvar_FindVar(name)))
        return;
    entry = CL_DemoFindDvar(name);
    if (entry) {
        if (!CL_DemoDvarStands(entry, Dvar_DisplayableLatchedValue(dvar)))
            CL_DemoTakeDvar(entry, name, dvar);
        return;
    }
    if (seek.dvarCount == seek.dvarCapacity) {
        const int capacity = seek.dvarCapacity ? seek.dvarCapacity * 2 : 64;
        demoDvar_t *grown = capacity <= MOST_DVARS ? realloc(seek.dvars, capacity * sizeof(*grown)) : NULL;
        if (!grown)
            return;
        seek.dvars = grown;
        seek.dvarCapacity = capacity;
    }
    entry = &seek.dvars[seek.dvarCount];
    *entry = (demoDvar_t){ .part = seek.start ? seek.start->file : 0 };
    if (CL_DemoTakeDvar(entry, name, dvar))
        ++seek.dvarCount;
}

/* After it. The value can differ from the one that was sent: one outside the setting's limits is refused. */
void CL_DemoDvarChanged(const char *name)
{
    const dvar_t *dvar;
    demoDvar_t *entry;

    if (!clientConnections[0].demoplaying || !(dvar = Dvar_FindVar(name)) || !(entry = CL_DemoFindDvar(name)))
        return;
    free(entry->changed);
    entry->changed = strdup(Dvar_DisplayableLatchedValue(dvar));
}

/* What the player's file has to say for a setting that would be written as `now`. The game writes that file while
 * a recording plays, and a closed tab or a crash leaves it as it was written last. */
const char *CL_DemoSavedValue(const char *name, const char *now)
{
    for (int i = seek.dvarCount - 1; i >= 0; --i) {
        const demoDvar_t *entry = &seek.dvars[i];
        if (I_stricmp(entry->name, name) != 0)
            continue;
        if (!CL_DemoDvarStands(entry, now))
            break;
        now = entry->saved;
    }
    return now;
}

static void CL_DemoRestoreDvar(const demoDvar_t *entry)
{
    const dvar_t *dvar = Dvar_FindVar(entry->name);
    char *mine = NULL;

    if (dvar && !CL_DemoDvarStands(entry, Dvar_DisplayableLatchedValue(dvar))) {
        if (!Dvar_HasLatchedValue(dvar))
            return;
        mine = strdup(Dvar_DisplayableLatchedValue(dvar));
    }
    Dvar_SetFromStringByName(entry->name, entry->value);
    if (mine || entry->waits)
        Dvar_SetFromStringByNameFromSource(entry->name, mine ? mine : entry->saved, DVAR_SOURCE_EXTERNAL);
    free(mine);
}

/* Puts back what the settings were before the map that begins at `file`. */
static void CL_DemoRestoreDvars(int file)
{
    while (seek.dvarCount && seek.dvars[seek.dvarCount - 1].part >= file) {
        demoDvar_t *entry = &seek.dvars[--seek.dvarCount];
        CL_DemoRestoreDvar(entry);
        CL_DemoFreeDvar(entry);
    }
}

/* The settings the recording has changed on this map, each with what it is now: name, value, name, value.
 * Returns the length; written when there is somewhere to write to. */
static int CL_DemoDvarsNow(char *to)
{
    int used = 0;

    for (int i = 0; i < seek.dvarCount; ++i) {
        const demoDvar_t *entry = &seek.dvars[i];
        /* What was not noted: the game module keeps it in its own state, or takes it as it is. */
        const char *value = entry->changed ? entry->changed : Dvar_GetVariantString(entry->name);
        const int name = (int)strlen(entry->name) + 1, length = (int)strlen(value) + 1;
        if (entry->part != seek.start->file)
            continue;
        if (to) {
            to[used] = entry->changed != NULL;
            memcpy(to + used + 1, entry->name, name);
            memcpy(to + used + 1 + name, value, length);
        }
        used += 1 + name + length;
    }
    return used;
}

/* The recording sets them again, as it had when the place was kept. */
static void CL_DemoSetDvars(const char *from, const char *end)
{
    while (from < end) {
        const int changed = *from;
        const char *name = from + 1, *value = name + strlen(name) + 1;
        CL_DemoRememberDvar(name);
        if (changed) {
            Dvar_SetFromStringByName(name, value);
            CL_DemoDvarChanged(name);
        }
#if defined(COD2_CODX) && COD2_CODX
        else
            Cod2x_SetClientDvar(name, value); /* takes only its own */
#endif
        from = value + strlen(value) + 1;
    }
}

/* ---- Bullet holes and other marks --------------------------------------------------------------------- */

static void CL_DemoNoteMark(const demoMark_t *mark)
{
    if (!clientConnections[0].demoplaying || clientConnections[0].isTimeDemo || !cg->snap ||
        cg->snap->serverTime < seek.marksFrom)
        return;
    if (seek.markCount == MOST_MARKS) {
        seek.markCount /= 2;
        memmove(seek.marks, seek.marks + seek.markCount, seek.markCount * sizeof(*seek.marks));
    } else if (seek.markCount == seek.markCapacity) {
        const int capacity = seek.markCapacity ? 2 * seek.markCapacity : MARKS_SHOWN;
        demoMark_t *const marks = realloc(seek.marks, capacity * sizeof(*marks));
        if (!marks)
            return;
        seek.marks = marks;
        seek.markCapacity = capacity;
    }
    seek.marks[seek.markCount] = *mark;
    seek.marks[seek.markCount++].time = cg->snap->serverTime;
}

int CL_DemoMark(MaterialHandle material, const vec_t *origin, const vec_t *dir, float orientation, const vec_t *color,
                float radius)
{
    if (seek.marksAgain)
        return 0;
    if (radius > 0)
        CL_DemoNoteMark(&(demoMark_t){
            .material = material,
            .origin = { origin[0], origin[1], origin[2] },
            .dir = { dir[0], dir[1], dir[2] },
            .color = { color[0], color[1], color[2], color[3] },
            .orientation = orientation,
            .radius = radius,
        });
    return cl_demoSeekStage == DEMO_SEEK_QUIET;
}

void CL_DemoMarksGone(void)
{
    CL_DemoNoteMark(&(demoMark_t){ 0 });
}

/* Those the game would have at this moment. */
static void CL_DemoMakeMarks(void)
{
    int first, last = 0;

    while (last < seek.markCount && seek.marks[last].time <= cg->snap->serverTime)
        ++last;
    for (first = last; first && last - first < MARKS_SHOWN && seek.marks[first - 1].radius > 0;)
        --first;
    CG_InitMarkPolys();
    seek.marksAgain = 1;
    for (; first < last; ++first) {
        const demoMark_t *const mark = &seek.marks[first];
        CG_ImpactMark(mark->material, mark->origin, mark->dir, mark->orientation, mark->color, mark->radius);
    }
    seek.marksAgain = 0;
}

/* ---- Places to go back to ---------------------------------------------------------------------------- */

static void CL_DemoKeepPlace(demoPlace_t *place)
{
    const clientConnection_t *conn = &clientConnections[0];
    const clientActive_t *cl = &clients[0];

    place->file = FS_FTell(conn->demofile);
    memcpy(place->music, seek.music, sizeof(place->music));
    SND_KeepLevels(&place->levels);
    CG_KeepViewWeapons(place->weapons);
    place->serverMessageSequence = conn->serverMessageSequence;
#if defined(COD2_CODX_147) && COD2_CODX_147
    CL_Cod2xDataSave(&place->scriptData);
#endif
    place->serverCommandSequence = conn->serverCommandSequence;
    place->lastExecutedServerCommand = conn->lastExecutedServerCommand;
    memcpy(place->serverCommands, conn->serverCommands, sizeof(place->serverCommands));
    place->snap = cl->snap;
    place->oldSnapServerTime = cl->oldSnapServerTime;
    place->parseEntitiesNum = cl->parseEntitiesNum;
    place->parseClientsNum = cl->parseClientsNum;
    place->serverId = cl->serverId;
    place->gameState = cl->gameState;
    memcpy(place->snapshots, cl->snapshots, sizeof(place->snapshots));
    memcpy(place->parseEntities, cl->parseEntities, sizeof(place->parseEntities));
    memcpy(place->parseClients, cl->parseClients, sizeof(place->parseClients));
    place->cg = *cg;
    place->cgs = *cgs;
    place->valid = 1;
}

/* Everything that follows time in the client, the game module, effects and sound. The loaded map, models,
 * materials, sounds and weapons stay. The camera (cl_demoControl) and the player's own input stay too, and so do
 * the team colours, which follow their settings. */
static void CL_DemoReturnToPlace(const demoPlace_t *place)
{
    clientConnection_t *conn = &clientConnections[0];
    clientActive_t *cl = &clients[0];
    const int otherInfo = strcmp(cl->gameState.stringData + cl->gameState.stringOffsets[1],
                                 place->gameState.stringData + place->gameState.stringOffsets[1]);

    if (cg->snap && cg->snap->serverTime >= seek.marksFrom)
        seek.marksFrom = cg->snap->serverTime + 1;
    SND_StopSounds((snd_stopsounds_arg_t)0);
    SND_ReturnToLevels(&place->levels);
    FX_FreeActive();
    for (int i = 0; i < 1024; ++i)
        CG_SafeDObjFree(i);

    FS_Seek(conn->demofile, place->file, 2);
    conn->serverMessageSequence = place->serverMessageSequence;
#if defined(COD2_CODX_147) && COD2_CODX_147
    CL_Cod2xDataRestore(&place->scriptData);
#endif
    conn->serverCommandSequence = place->serverCommandSequence;
    conn->lastExecutedServerCommand = place->lastExecutedServerCommand;
    memcpy(conn->serverCommands, place->serverCommands, sizeof(place->serverCommands));
    CL_ClearConfigStringParts();

    cl->snap = place->snap;
    cl->serverTime = cl->oldServerTime = cl->oldFrameServerTime = 0;
    cl->oldSnapServerTime = place->oldSnapServerTime;
    cl->extrapolatedSnapshot = cl->newSnapshots = 0;
    cl->parseEntitiesNum = place->parseEntitiesNum;
    cl->parseClientsNum = place->parseClientsNum;
    cl->serverId = place->serverId;
    cl->gameState = place->gameState;
    if (otherInfo)
        CL_SystemInfoChanged();
    memcpy(cl->snapshots, place->snapshots, sizeof(cl->snapshots));
    memcpy(cl->parseEntities, place->parseEntities, sizeof(cl->parseEntities));
    memcpy(cl->parseClients, place->parseClients, sizeof(cl->parseClients));

    *cg = place->cg;
    *cgs = place->cgs;
    cg->snap = cg->nextSnap = NULL;
    cg->latestSnapshotNum = 0;
    memset(cg->iEntityLastType, 0, sizeof(cg->iEntityLastType));
    memset(cg->pEntityLastXModel, 0, sizeof(cg->pEntityLastXModel));
    memset(cg_entities, 0, 1024 * sizeof(*cg_entities));
    for (int i = 0; i < 64; ++i) {
        XAnimClearTree(cg->bgs.clientinfo[i].pXAnimTree);
        cg->bgs.clientinfo[i].dobjDirty = 1;
    }
    for (int i = 0; i < 8; ++i) {
        XAnimClearTree(cgs->corpseinfo[i].pXAnimTree);
        cgs->corpseinfo[i].dobjDirty = 1;
    }
    CG_ReturnToViewWeapons(place->weapons);
    CG_InitLocalEntities();
    CG_InitMarkPolys();
    Com_ClientDObjClearAllSkel();
    CL_ResetSkeletonCache(0);
    CL_SetADS(0);
    legacyHacks->cl_stance = 0;
    Con_ClearNotify();
    Con_ClearSubtitles();

    CG_ParseCodinfo();
    CG_ParseFog();
    seek.ambient = 1;
    memcpy(seek.music, place->music, sizeof(seek.music));
}

/* The weapon and the scoped view share an idle clock. Its increments are rounded on every
 * frame, and the snapshots we skip entirely run neither calculation. Keep the actual phase
 * of the last drawn frame before reading a message. Never replace it with a jump's estimate. */
static void CL_DemoKeepIdle(void)
{
    const int64_t elapsed = (int64_t)cg->time - seek.start->time;
    if (cl_demoControl.seeking || cg->time <= 0 || elapsed < 0)
        return;
    if (!seek.idleSpacing)
        seek.idleSpacing = 250;
    while (elapsed / seek.idleSpacing >= IDLE_SAMPLES) {
        for (int i = 0; i < IDLE_SAMPLES / 2; ++i)
            seek.idle[i] = seek.idle[2 * i].time ? seek.idle[2 * i] : seek.idle[2 * i + 1];
        memset(seek.idle + IDLE_SAMPLES / 2, 0, sizeof(seek.idle) / 2);
        seek.idleSpacing *= 2;
    }
    demoIdle_t *sample = &seek.idle[elapsed / seek.idleSpacing];
    if (!sample->time)
        *sample = (demoIdle_t){cg->time, cg->weapIdleTime};
}

/* Land one of the undrawn frames exactly on the last known phase, then play on normally. */
static demoIdle_t CL_DemoIdleBefore(int now, int target)
{
    if (seek.idleSpacing && target >= seek.start->time) {
        int64_t slot = ((int64_t)target - seek.start->time) / seek.idleSpacing;
        if (slot >= IDLE_SAMPLES)
            slot = IDLE_SAMPLES - 1;
        for (; slot >= 0 && seek.start->time + (slot + 1) * seek.idleSpacing > now; --slot) {
            demoIdle_t sample = seek.idle[slot];
            if (sample.time && sample.time > now && sample.time <= target)
                return sample;
        }
    }
    return (demoIdle_t){0};
}

/* One more, when the last is long enough ago. The message was read and the game module has not seen it yet. */
static void CL_DemoKeepAnother(void)
{
    const clientConnection_t *conn = &clientConnections[0];
    const int time = clients[0].snap.serverTime;
    const char *last = conn->serverCommands[conn->lastExecutedServerCommand & 127];
    char *settings;
    int length;

    if (!seek.start || !seek.start->valid || conn->state != CA_ACTIVE || conn->isTimeDemo || !cg->snap)
        return;
    if (!seek.places.limit) {
        seek.places.limit = PLACES_BYTES - 2 * (int)sizeof(demoPlace_t) - (int)sizeof(seek) -
                             MOST_MARKS * (int)sizeof(demoMark_t);
        seek.places.spacing = PLACES_MSEC;
        seek.start->time = time;
    }
    CL_DemoKeepIdle();
    if (time - seek.start->time < seek.places.spacing || !DemoPlaces_Wanted(&seek.places, time))
        return;
    if (seek.refused && time >= seek.refused && time - seek.refused < seek.places.spacing)
        return;
    if (*last == 'x' || *last == 'y') /* a long config string has come in part */
        return;
    if (!seek.place)
        seek.place = calloc(1, sizeof(*seek.place));
    length = CL_DemoDvarsNow(NULL);
    settings = seek.place ? malloc(length + 1) : NULL;
    seek.refused = time;
    if (!settings)
        return;
    CL_DemoDvarsNow(settings);
    CL_DemoKeepPlace(seek.place);
    /* A return clears these. As they were in the first place they take no room. */
    memcpy(seek.place->cg.activeSnapshots, seek.start->cg.activeSnapshots, sizeof(seek.place->cg.activeSnapshots));
    memcpy(seek.place->cg.iEntityLastType, seek.start->cg.iEntityLastType, sizeof(seek.place->cg.iEntityLastType));
    memcpy(seek.place->cg.pEntityLastXModel, seek.start->cg.pEntityLastXModel, sizeof(seek.place->cg.pEntityLastXModel));
    seek.refused = DemoPlaces_Keep(&seek.places, time, seek.place, seek.start, sizeof(*seek.place), settings, length)
                       ? 0 : time;
    free(settings);
}

/* To the last place that leaves room for the frames before the target; without one, to the start of the map. */
static void CL_DemoGoBack(const demoKept_t *kept)
{
    CL_DemoRestoreDvars(seek.start->file);
    if (kept) {
        DemoPlaces_Read(kept, seek.place, seek.start, sizeof(*seek.place));
        CL_DemoReturnToPlace(seek.place);
        seek.returned = 1;
        CL_DemoSetDvars((const char *)kept->data + kept->difference, (const char *)kept->data + kept->bytes);
    } else {
        CL_DemoReturnToPlace(seek.start);
        cgs->processedSnapshotNum = seek.start->serverMessageSequence;
        seek.returned = 0;
    }
    clientConnections[0].state = CA_PRIMED;
}

static void CL_DemoForgetPlaces(void)
{
    if (seek.start)
        seek.start->valid = 0;
    DemoPlaces_Clear(&seek.places);
    seek.places.limit = seek.refused = 0;
    seek.markCount = seek.marksFrom = 0;
    seek.idleSpacing = 0;
    memset(seek.idle, 0, sizeof(seek.idle));
}

/* The game module was started: by a new game state, or again in the middle by a change of the display. */
void CL_DemoNewGame(void)
{
    CL_DemoForgetPlaces();
    seek.newGame = clientConnections[0].demoplaying;
    seek.returned = 0;
}

void CL_DemoMessageRead(void)
{
    if (!seek.newGame) {
        CL_DemoKeepAnother();
        return;
    }
    seek.newGame = 0;
    if (clientConnections[0].state != CA_PRIMED || clients[0].snap.valid || clientConnections[0].isTimeDemo)
        return;
    if (!seek.start)
        seek.start = calloc(1, sizeof(*seek.start));
    if (seek.start)
        CL_DemoKeepPlace(seek.start);
}

/* ---- The jump ---------------------------------------------------------------------------------------- */

void CL_DemoSeekAmbient(void)
{
    seek.ambient = 1;
}

int CL_DemoSeekReturned(void)
{
    const int returned = seek.returned;

    seek.returned = 0;
    return returned;
}

void CL_DemoSeekMusic(const char *alias)
{
    if (clientConnections[0].demoplaying)
        I_strncpyz(seek.music, alias, sizeof(seek.music));
}

static void CL_DemoSeekEnd(void)
{
    clientActive_t *cl = &clients[0];
    const int ambient = seek.ambient;
    const snd_alias_t *music = seek.music[0] ? CL_PickSoundAlias(seek.music) : NULL;

    if (cl_demoSeekStage == DEMO_SEEK_QUIET && seek.skipped) /* given up on the way */
        CL_DemoMakeMarks();
    cl_demoSeekStage = DEMO_SEEK_NONE;
    cl_demoControl.seeking = 0;
    cl_demoControl.targetTime = cl->serverTime;
    cl_demoControl.remainder = 0;
    cl_demoControl.pendingSteps = 0;
    cl_demoControl.lastRealtime = cls.realtime;
    cl_demoControl.clockStarted = 1;
    cl_demoControl.justSought = 1;
    cl->oldServerTime = cl->serverTime;
    cl->oldFrameServerTime = cl->snap.serverTime;
    cl->serverTimeDelta = cl->serverTime - cls.realtime;
    cl->newSnapshots = 0;
#if COD2_FEATURE_RUMBLE
    CG_StopAllRumbles();
#endif
    /* How far shadows reach moves with the time between two drawn frames. The jump is none of that time: a long one
     * would leave no player a shadow. */
    R_ResetShadowCookies();
    seek.ambient = 0;
    if (ambient)
        CG_StartAmbient();
    /* Only a looping piece is still playing at the target. */
    if (music && (music->flags & 1))
        SND_PlayMusicAlias(music, SASYS_CGAME);
}

/* 0: the end, or the recording is no longer playing. */
static int CL_DemoReadNext(void)
{
    if (CL_DemoAtEnd())
        return 0;
    msg_unpackByTable = 1;
    CL_ReadDemoMessage();
    msg_unpackByTable = 0;
    return cl_demoControl.seeking && clientConnections[0].state >= CA_PRIMED;
}

static int CL_DemoSliceOver(void)
{
    return Sys_Milliseconds() - seek.slice >= 0;
}

/* Back in this map, to the start of another one, or on from here. */
static int CL_DemoSeekBegin(void)
{
    clientConnection_t *conn = &clientConnections[0];
    clientActive_t *cl = &clients[0];
    const demoPart_t *part = &seek.facts->parts[seek.part];

    if (CL_DemoPart() == seek.part) {
        const demoKept_t *kept = DemoPlaces_Find(&seek.places, seek.target - FRAMES_MSEC - PLACE_AHEAD_MSEC);
        if (conn->state == CA_ACTIVE && cg->snap && seek.target >= cl->serverTime &&
            (!kept || kept->time <= cl->snap.serverTime))
            return 1;
        if (seek.start && seek.start->valid) {
            CL_DemoGoBack(kept);
            return 1;
        }
    }

    /* The first message of a map stands for itself, as at the start of a recording. */
    SND_StopSounds((snd_stopsounds_arg_t)0);
    Con_ClearNotify();
    Con_ClearSubtitles();
    CL_DemoRestoreDvars((int)part->offset);
    FS_Seek(conn->demofile, (long)part->offset, 2);
    memset(conn->serverCommands, 0, sizeof(conn->serverCommands));
    conn->serverCommandSequence = conn->lastExecutedServerCommand = 0;
    CL_ClearConfigStringParts();
    seek.ambient = 1;
    seek.music[0] = '\0';
    CL_ReadDemoMessage();
    if (!cl_demoControl.seeking || conn->state < CA_PRIMED)
        return 0;
    seek.slice = Sys_Milliseconds() + FIRST_SLICE_MSEC; /* the map had its own loading screen */
    return 1;
}

/* State only, to `until`. 1: there, or no further; 0: the slice is over; -1: no recording any more. */
static int CL_DemoSeekQuietly(int until)
{
    clientConnection_t *conn = &clientConnections[0];
    clientActive_t *cl = &clients[0];

    while (conn->state != CA_ACTIVE || cl->snap.serverTime <= until) {
        if (!CL_DemoReadNext()) {
            if (!cl_demoControl.seeking)
                return -1;
            if (conn->state != CA_ACTIVE)
                return 1;
            /* The server left before the end the facts gave. The last picture needs the last snapshot still ahead
             * of it, so this begins again with the right target. */
            seek.target = cl->snap.serverTime - 1;
            seek.begun = 0;
            return 0;
        }
        if (!cl->newSnapshots)
            continue;
        cl->newSnapshots = 0;
        if (conn->state == CA_PRIMED) {
            if (cl->snap.snapFlags & 2)
                continue;
            conn->state = CA_ACTIVE;
        }
        if (cl->snap.serverTime > until)
            break;
        cg->oldTime = cg->time;
        cg->time = cg->bgs.time = cl->snap.serverTime;
        cg->demoType = DEMO_TYPE_CLIENT;
        cl->serverTime = cl->oldServerTime = cg->time;
        /* Many a mark is made only when it is near enough to be seen. */
        memcpy((*(FxHelper **)imp_theFxHelper)->mCamera.vieworg, cl->snap.ps.origin, sizeof(vec3_t));
        cl_demoSeekStepping = 1;
        *(void **)imp_bgs = &cg->bgs;
        CG_ProcessSnapshots();
        if (cg->nextSnap && !(cg->nextSnap->snapFlags & 2))
            CG_SkipViewWeapons(&cg->nextSnap->ps, cg->oldTime ? cg->time - cg->oldTime : 0);
        *(void **)imp_bgs = 0;
        cl_demoSeekStepping = 0;
        seek.skipped = 1;
        if (!cl_demoControl.seeking)
            return -1;
        if (CL_DemoSliceOver())
            return 0;
    }
    return 1;
}

/* A whole frame of the game module that is not drawn. */
static int CL_DemoSeekStep(int time)
{
    clientActive_t *cl = &clients[0];

    while (cl->snap.serverTime <= time)
        if (!CL_DemoReadNext()) {
            if (!cl_demoControl.seeking)
                return 0;
            if (time > cl->snap.serverTime - 1)
                time = cl->snap.serverTime - 1;
            seek.target = time;
            break;
        }
    cl->newSnapshots = 0;
    cl->serverTime = cl->oldServerTime = time;
    cl_demoSeekStepping = 1;
    r_skipScene = 1;
    CG_DrawActiveFrame(time, DEMO_TYPE_CLIENT, (CubemapShot)0, 0, 1);
    r_skipScene = 0;
    cl_demoSeekStepping = 0;
    if (cg->nextSnap)
        CG_StepHealthDisplay();
    return cl_demoControl.seeking;
}

#if COD2_HOSTED
#include "cl_demo_seek/01.inc"
#endif
void CL_DemoSeekFrame(void)
{
    clientActive_t *cl = &clients[0];

#if COD2_HOSTED
    if (CL_DemoJumpWaits())
        return;
#endif
    seek.slice = Sys_Milliseconds() + (seek.begun ? NEXT_SLICE_MSEC : FIRST_SLICE_MSEC);
    if (!seek.begun) {
        seek.begun = 1;
        seek.skipped = 0;
        seek.frames = 0;
        cl_demoSeekStage = DEMO_SEEK_QUIET;
        if (!CL_DemoSeekBegin()) {
            CL_DemoSeekGiveUp();
            return;
        }
    }

    if (!seek.frames) {
        const int reached = CL_DemoSeekQuietly(seek.target - FRAMES_MSEC);
        if (reached < 0)
            return;
        if (!reached) {
            cl->oldFrameServerTime = cl->snap.serverTime;
            return;
        }
        if (clientConnections[0].state != CA_ACTIVE) { /* it ended before the map's first picture */
            cl_demoSeekStage = DEMO_SEEK_NONE;
            cl_demoControl.seeking = 0;
            return;
        }
        seek.frames = 1;
        seek.resumeIdle = CL_DemoIdleBefore(cg->snap ? cg->time : cl->snap.serverTime, seek.target);
    }

    for (;;) {
        const int now = cg->snap ? cg->time : cl->snap.serverTime;
        int time;
        if (cl_demoSeekStage == DEMO_SEEK_QUIET && now >= seek.target - EFFECTS_MSEC) {
            cl_demoSeekStage = DEMO_SEEK_EFFECTS;
            if (seek.skipped && cg->snap) { /* marks and smoke outlive the seconds that follow */
                CL_DemoMakeMarks();
                *(void **)imp_bgs = &cg->bgs;
                CG_PlaySmokeGrenadesAtTime(cg->time);
                CG_ResetLowHealthOverlay();
                *(void **)imp_bgs = 0;
            }
        }
        time = !cg->snap ? now : now + (cl_demoSeekStage == DEMO_SEEK_QUIET ? QUIET_STEP_MSEC : STEP_MSEC);
        if (cl_demoSeekStage == DEMO_SEEK_QUIET) {
            seek.skipped = 1;
            if (time > seek.target - EFFECTS_MSEC)
                time = seek.target - EFFECTS_MSEC;
        }
        if (time > seek.target)
            time = seek.target;
        if (seek.resumeIdle.time && time > seek.resumeIdle.time)
            time = seek.resumeIdle.time;
        if (!CL_DemoSeekStep(time))
            return;
        if (seek.resumeIdle.time && cl->serverTime == seek.resumeIdle.time) {
            cg->weapIdleTime = seek.resumeIdle.phase;
            seek.resumeIdle.time = 0;
        }
        if (cl->serverTime >= seek.target)
            break;
        if (CL_DemoSliceOver()) {
            cl->oldFrameServerTime = cl->snap.serverTime;
            return;
        }
    }
    CL_DemoSeekEnd();
}

static const demoFacts_t *CL_DemoFactsToJump(void)
{
    const demoFacts_t *facts = CL_DemoReadFacts(FACTS_WAIT_MSEC);

    if (facts && facts->partCount)
        return facts;
    Com_Printf(facts || seek.factsFailed ? "This recording cannot be read for jumping.\n"
                                         : "The recording is still being read. Try again in a moment.\n");
    return NULL;
}

int CL_DemoSeek(int time)
{
    const demoFacts_t *facts;
    int part;

    if (!clientConnections[0].demoplaying || clientConnections[0].isTimeDemo)
        return 0;
#if COD2_HOSTED
    if (CL_DemoJumpLater(ASKED_PLACE, time))
        return 1;
#endif
    facts = CL_DemoFactsToJump();
    if (!facts)
        return 0;

    /* The picture needs a snapshot after it as well, so the last one is a millisecond before the end. A map
     * without two snapshots has no picture. */
    part = -1;
    for (int i = 0; i < facts->partCount; ++i)
        if (facts->parts[i].end > facts->parts[i].start && (part < 0 || facts->parts[i].start <= time))
            part = i;
    if (part < 0) {
        Com_Printf("This recording cannot be read for jumping.\n");
        return 0;
    }
    if (time >= facts->parts[part].end)
        time = CL_DemoTime(facts->parts[part].end - 1);
    if (time < 0)
        time = 0;
    seek.part = part;
    seek.target = (int)(facts->parts[seek.part].serverTime + (time - facts->parts[seek.part].start));
    seek.from = CL_DemoPosition();
    seek.to = time;
    seek.begun = 0;

    CL_DemoControlStart();
    cl_demoControl.ended = 0;
    cl_demoControl.pendingSteps = 0;
    cl_demoControl.seeking = 1;
    return 1;
}

/* `demo <name> <time>`: starts there. What is not a time in the recording changes nothing. */
void CL_DemoStartAt(const char *text)
{
    char *end;
    const long time = strtol(text, &end, 10);

#if COD2_HOSTED
    if (CL_DemoStartLater(text))
        return;
#endif
    if (*text < '0' || *text > '9' || *end || clientConnections[0].state < CA_PRIMED || !CL_DemoReadFacts(FACTS_WAIT_MSEC))
        return;
    if (time < CL_DemoLength())
        CL_DemoSeek((int)time);
}

int CL_DemoSeekCancel(void)
{
    if (!cl_demoControl.seeking)
        return 0;
    if (!seek.begun) {
        cl_demoControl.seeking = 0;
        return 1;
    }
    /* Here the last seconds were not shown; the picture is that of the moment, without older effects. */
    if (clientConnections[0].state == CA_ACTIVE && cg->snap) {
        seek.target = clients[0].serverTime;
        CL_DemoSeekEnd();
    } else {
        seek.target = seek.facts->parts[seek.part].serverTime;
    }
    return 1;
}

int CL_DemoSeekRound(int next)
{
    const demoFacts_t *facts;
    int now, target = -1;

    if (!clientConnections[0].demoplaying || clientConnections[0].isTimeDemo)
        return 0;
#if COD2_HOSTED
    if (CL_DemoJumpLater(ASKED_ROUND, next))
        return 1;
#endif
    facts = CL_DemoFactsToJump();
    if (!facts)
        return 0;
    if (!facts->roundCount) {
        Com_Printf("There are no rounds in this recording.\n");
        return 0;
    }
    now = cl_demoControl.seeking ? seek.to : CL_DemoPosition();
    for (int i = 0; i < facts->roundCount; ++i) {
        const int start = CL_DemoTime(facts->rounds[i].start);
        if (next) {
            if (start > now)
                return CL_DemoSeek(start);
        } else if (start + ROUND_START_MSEC <= now || (target < 0 && start <= now)) {
            target = start;
        }
    }
    return target < 0 ? 0 : CL_DemoSeek(target);
}

void CL_DemoSeekState(demoSeekState_t *state)
{
    *state = (demoSeekState_t){
        .running = cl_demoControl.seeking,
        .from = seek.from,
        .to = seek.to,
        .now = seek.begun ? CL_DemoPosition() : seek.from,
    };
}

/* The recording may play on, so the settings stay remembered. */
static void CL_DemoSeekGiveUp(void)
{
    demoDvar_t *const dvars = seek.dvars;
    const int count = seek.dvarCount, capacity = seek.dvarCapacity;

    cl_demoSeekStage = DEMO_SEEK_NONE;
    cl_demoSeekStepping = 0;
    r_skipScene = 0;
    msg_unpackByTable = 0;
    cl_demoControl.seeking = 0;
    if (seek.factsFile)
        FS_FCloseFile(seek.factsFile);
    DemoFacts_Close(seek.facts);
    CL_DemoForgetPlaces();
    free(seek.start);
    free(seek.place);
    free(seek.marks);
    memset(&seek, 0, sizeof(seek));
    seek.dvars = dvars;
    seek.dvarCount = count;
    seek.dvarCapacity = capacity;
}

/* Playback is over: the player's own settings come back. */
void CL_DemoSeekReset(void)
{
    CL_DemoRestoreDvars(0);
    free(seek.dvars);
    seek.dvars = NULL;
    seek.dvarCapacity = 0;
    CL_DemoSeekGiveUp();
}

/* ---- Commands ---------------------------------------------------------------------------------------- */

static void CL_DemoSeek_f(void)
{
    char *end = NULL;
    long time;

    if (!CL_DemoControlAllowed())
        return;
    time = Cmd_Argc() == 2 ? strtol(Cmd_Argv(1), &end, 10) : 0;
    if (!end || end == Cmd_Argv(1) || *end) {
        Com_Printf("Usage: demo_seek <milliseconds from the start of the recording>\n");
        return;
    }
    CL_DemoSeek(time < 0 ? 0 : time > INT_MAX ? INT_MAX : (int)time);
}

static void CL_DemoRound_f(void)
{
    if (!CL_DemoControlAllowed())
        return;
    if (Cmd_Argc() == 2 && I_stricmp(Cmd_Argv(1), "next") == 0)
        CL_DemoSeekRound(1);
    else if (Cmd_Argc() == 2 && I_stricmp(Cmd_Argv(1), "previous") == 0)
        CL_DemoSeekRound(0);
    else
        Com_Printf("Usage: demo_round <next|previous>\n");
}

void CL_DemoSeekRegisterCommands(void)
{
    Cmd_AddCommand("demo_seek", CL_DemoSeek_f);
    Cmd_AddCommand("demo_round", CL_DemoRound_f);
}

void CL_DemoSeekRemoveCommands(void)
{
    Cmd_RemoveCommand("demo_seek");
    Cmd_RemoveCommand("demo_round");
}
#endif
