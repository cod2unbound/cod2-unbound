/* Watching a recording leaves the player's settings alone. The server command that sets one, the settings, the
 * writer of the player's file and the memory of the recording are the engine's own; around them the file is a
 * buffer that is written after every frame in which a saved setting changed, as Com_Frame does.
 * Whatever ends the playback, the file has to say what the player chose: also when the game is gone in the middle. */
#undef NDEBUG
#include "PC/client_mp/cl_demo_places.c"
#include "PC/client_mp/cl_demo_seek.c"
#include <assert.h>
#include <ctype.h>
#include <stdarg.h>
#include <stdio.h>
#include <strings.h>

extern const dvar_t *Dvar_RegisterBool(const char *name, unsigned char value, unsigned short flags);
extern const dvar_t *Dvar_RegisterInt(const char *name, int value, int min, int max, unsigned short flags);
extern const dvar_t *Dvar_RegisterFloat(const char *name, float value, float min, float max, unsigned short flags);
extern const dvar_t *Dvar_RegisterString(const char *name, const char *value, unsigned short flags);
extern void Dvar_SetCommand(const char *name, const char *value);
extern void Dvar_WriteVariables(fileHandle_t f);
extern const char *Dvar_GetString(const char *name);

enum { SAVED = 0x1, LATCH = 0x20, CHEAT = 0x80 };

clientConnection_t clientConnections[1];
clientActive_t clients[1];
clientStatic_t cls;
cg_t cgArray[1];
unsigned char cgsArray[sizeof(cgs_t)];
static centity_t entities[1024];
centity_t *cg_entities = entities;
static LegacyHacks hacks;
LegacyHacks *legacyHacks = &hacks;
Bool r_skipScene;
int msg_unpackByTable;
demoControl_t cl_demoControl;
int dvarCount, dvar_modifiedFlags;
dvar_t *sortedDvars;
const dvar_t *com_logfile;
const char str_00219524[] = "off", str_00219528[] = "on";

/* ---- Services ----------------------------------------------------------------------------------------- */

void Com_Error(errorParm_t code, const char *format, ...)
{
    va_list args;
    (void)code;
    va_start(args, format);
    vfprintf(stderr, format, args);
    va_end(args);
    abort();
}
void Com_Printf(const char *format, ...) { (void)format; }
void Com_PrintMessage(print_msg_type_t type, const char *message) { (void)type, (void)message; }
char *CopyStringInternal(const char *s) { return strdup(s); }
void Z_FreeInternal(void *p) { free(p); }
void *Z_MallocInternal(int size) { return calloc(1, size); }
int I_stricmp(const char *a, const char *b) { return strcasecmp(a, b); }
int stricmp(const char *a, const char *b) { return strcasecmp(a, b); }
int strnicmp(const char *a, const char *b, size_t n) { return strncasecmp(a, b, n); }
int ___tolower(int c) { return tolower(c); }
void I_strncpyz(char *to, const char *from, int size) { snprintf(to, size, "%s", from); }
int Com_sprintf(char *to, int size, const char *format, ...)
{
    va_list args;
    int length;
    va_start(args, format);
    length = vsnprintf(to, size, format, args);
    va_end(args);
    return length;
}
char *va(const char *format, ...)
{
    static char out[4096];
    va_list args;
    va_start(args, format);
    vsnprintf(out, sizeof(out), format, args);
    va_end(args);
    return out;
}

void FS_FCloseFile(fileHandle_t f) { (void)f; abort(); }
void DemoFacts_Close(demoFacts_t *facts) { assert(!facts); }

static char saved[4096];
void FS_Printf(fileHandle_t f, const char *format, ...)
{
    const size_t used = strlen(saved);
    va_list args;
    assert(f == 1);
    va_start(args, format);
    vsnprintf(saved + used, sizeof(saved) - used, format, args);
    va_end(args);
}

/* CoD2x takes only its own two, which are not saved. */
int Cod2x_SetClientDvar(const char *name, const char *value) { (void)name, (void)value; return 0; }

/* CG_SetClientDvarFromServer of cg_servercmds_mp.c */
#include "demo_settings_command.h"

/* ---- The test ------------------------------------------------------------------------------------------ */

static void frame(void)
{
    if (!(dvar_modifiedFlags & SAVED))
        return;
    dvar_modifiedFlags &= ~SAVED;
    saved[0] = '\0';
    Dvar_WriteVariables(1);
}

/* What a game that starts now would read. */
static void file_says(const char *name, const char *value)
{
    char line[256];
    snprintf(line, sizeof(line), "seta %s \"%s\"\n", name, value);
    if (!strstr(saved, line)) {
        fprintf(stderr, "not in the player's file: %sbut:\n%s", line, saved);
        abort();
    }
}

static void is(const char *name, const char *value)
{
    if (strcmp(Dvar_GetVariantString(name), value)) {
        fprintf(stderr, "%s is %s, not %s\n", name, Dvar_GetVariantString(name), value);
        abort();
    }
}

static void recording_sets(const char *name, const char *value)
{
    CG_SetClientDvarFromServer(name, value);
    frame();
}

static void player_sets(const char *name, const char *value)
{
    Dvar_SetCommand(name, value);
    frame();
}

static void mine(void)
{
    static const char *const names[][2] = {
        { "r_drawSun", "1" }, { "com_maxfps", "333" }, { "rate", "5000" }, { "server16", "" },
        { "cg_viewsize", "87.5" }, { "r_mode_test", "3" },
    };
    for (size_t i = 0; i < sizeof(names) / sizeof(names[0]); ++i)
        file_says(names[i][0], names[i][1]);
}

static void watch(void)
{
    clientConnections[0].demoplaying = 1;
}

/* CL_Disconnect: every way out of a recording goes through it, then the next frame, if there is one. */
static void leave(int quit)
{
    CL_DemoSeekReset();
    clientConnections[0].demoplaying = 0;
    if (!quit)
        frame();
}

static void recording(void)
{
    recording_sets("r_drawSun", "0");
    recording_sets("com_maxfps", "125");
    recording_sets("com_maxfps", "99999"); /* outside the setting's limits: refused */
    recording_sets("rate", "25000");
    recording_sets("server16", "someone's choices");
    recording_sets("cg_viewsize", "62.123456789");
    recording_sets("r_mode_test", "1");
    recording_sets("cg_cheat_test", "9");
}

int main(void)
{
    demoPlace_t *place;
    char *kept;
    int length;

    Dvar_RegisterBool("r_drawSun", 0, SAVED);
    Dvar_RegisterInt("com_maxfps", 85, 0, 1000, SAVED);
    Dvar_RegisterInt("rate", 25000, 1000, 25000, SAVED);
    Dvar_RegisterString("server16", "", SAVED);
    Dvar_RegisterFloat("cg_viewsize", 100.0f, 30.0f, 100.0f, SAVED);
    Dvar_RegisterInt("r_mode_test", 3, 0, 9, SAVED | LATCH);
    Dvar_RegisterInt("cg_cheat_test", 4, 0, 9, CHEAT);
    Dvar_RegisterInt("snd_volume_test", 5, 0, 9, SAVED);
    player_sets("r_drawSun", "1");
    player_sets("com_maxfps", "333");
    player_sets("rate", "5000");
    player_sets("cg_viewsize", "87.5");
    dvar_modifiedFlags |= SAVED;
    frame();
    mine();

    /* A server, not a recording: its values stay, as they always have. */
    recording_sets("rate", "25000");
    file_says("rate", "25000");
    player_sets("rate", "5000");

    for (int quit = 0; quit < 2; ++quit) {
        watch();
        recording();
        is("r_drawSun", "0"), is("com_maxfps", "125"), is("rate", "25000"), is("cg_cheat_test", "9");
        mine(); /* the tab is closed here, or the game crashes */
        recording();
        mine();
        leave(quit);
        mine();
        is("r_drawSun", "1"), is("com_maxfps", "333"), is("rate", "5000"), is("server16", ""), is("cg_viewsize", "87.5");
        is("r_mode_test", "3"), is("cg_cheat_test", "4");
    }

    /* What the player changes while watching stays: a setting of their own, and one the recording had changed. */
    watch();
    recording();
    player_sets("snd_volume_test", "2");
    file_says("snd_volume_test", "2");
    player_sets("rate", "10000");
    file_says("rate", "10000"), file_says("r_drawSun", "1");
    recording_sets("rate", "20000"); /* and the recording changes it once more */
    is("rate", "20000"), file_says("rate", "10000");
    leave(0);
    is("rate", "10000"), file_says("rate", "10000"), file_says("snd_volume_test", "2"), is("r_drawSun", "1");
    player_sets("rate", "5000");

    /* Later maps of the recording, and a jump back to the first. */
    watch();
    recording_sets("rate", "15000");
    place = calloc(1, sizeof(*place));
    place->file = 700;
    seek.start = place;
    recording_sets("rate", "20000");
    recording_sets("r_drawSun", "0");
    mine();
    CL_DemoRestoreDvars(700);
    frame();
    is("rate", "15000"), is("r_drawSun", "1"), mine();
    /* Back to a place later on that map: what the recording had set by then, and still none of it in the file. */
    recording_sets("rate", "20000");
    recording_sets("r_drawSun", "0");
    recording_sets("com_maxfps", "99999"); /* refused */
    kept = malloc(length = CL_DemoDvarsNow(NULL));
    assert(CL_DemoDvarsNow(kept) == length);
    recording_sets("rate", "1000");
    recording_sets("cg_viewsize", "50");
    CL_DemoRestoreDvars(700);
    frame();
    is("rate", "15000"), is("cg_viewsize", "87.5"), mine();
    CL_DemoSetDvars(kept, kept + length);
    frame();
    free(kept);
    is("rate", "20000"), is("r_drawSun", "0"), is("com_maxfps", "333"), is("cg_viewsize", "87.5"), mine();
    CL_DemoRestoreDvars(700);
    frame();
    is("rate", "15000"), is("r_drawSun", "1"), is("com_maxfps", "333"), mine();

    recording_sets("rate", "20000");
    CL_DemoSeekGiveUp(); /* a jump that can't be made; the recording plays on */
    recording_sets("r_drawSun", "0");
    mine();
    leave(0);
    is("rate", "5000"), is("r_drawSun", "1"), mine();

    /* A choice that waits for a restart still waits: one from before, and one made while watching. */
    player_sets("r_mode_test", "7");
    dvar_modifiedFlags |= SAVED, frame();
    file_says("r_mode_test", "7"), is("r_mode_test", "3");
    watch();
    recording_sets("r_mode_test", "1");
    is("r_mode_test", "1"), file_says("r_mode_test", "7");
    leave(0);
    is("r_mode_test", "3");
    dvar_modifiedFlags |= SAVED, frame();
    file_says("r_mode_test", "7");
    watch();
    recording_sets("r_mode_test", "1");
    player_sets("r_mode_test", "8");
    dvar_modifiedFlags |= SAVED, frame();
    file_says("r_mode_test", "8");
    leave(0);
    is("r_mode_test", "3");
    dvar_modifiedFlags |= SAVED, frame();
    file_says("r_mode_test", "8");

    /* Nothing is remembered from one recording to the next, or to a server. */
    assert(!seek.dvars && !seek.dvarCount && !seek.dvarCapacity);
    recording_sets("r_drawSun", "0");
    file_says("r_drawSun", "0");

    puts("settings while a recording plays: ok");
    return 0;
}
