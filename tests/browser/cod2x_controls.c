/* The CoD2x client controls of the browser build: what a new connection resets, the lines about
 * the server's CoD2x changes, increase and decrease, and the names a page only accepts.
 * Run with emcc -O2 -UNDEBUG -DWEB_BUILD=1 -DCOD2_CODX=1 -w -Isrc -Isrc/headers -Isrc/PC/qcommon
 * -Isrc/web/seams -I. tests/browser/cod2x_controls.c -sERROR_ON_UNDEFINED_SYMBOLS=0
 * -o controls.js && node controls.js */
#include "PC/qcommon/cod2x_features.c"
#include <assert.h>

static dvar_t variables[24];
static int count, poses, commandCount, argc;
static char printed[2048];
static char *argv[2];
static struct { const char *name; void (*run)(void); } commands[4];

const dvar_t *Dvar_FindVar(const char *name)
{
    for (int i = 0; i < count; ++i)
        if (!strcmp(variables[i].name, name))
            return &variables[i];
    return NULL;
}
static dvar_t *add(const char *name, int type, unsigned short flags)
{
    assert(count < 24 && !Dvar_FindVar(name));
    dvar_t *var = &variables[count++];
    var->name = name;
    var->type = type;
    var->flags = flags;
    return var;
}
const dvar_t *Dvar_RegisterBool(const char *name, unsigned char value, unsigned short flags)
{
    dvar_t *var = add(name, 0, flags);
    var->current.enabled = value;
    return var;
}
const dvar_t *Dvar_RegisterInt(const char *name, int value, int min, int max, unsigned short flags)
{
    dvar_t *var = add(name, 5, flags);
    var->current.integer = value;
    var->domain.integer.min = min;
    var->domain.integer.max = max;
    return var;
}
void Dvar_SetInt(const dvar_t *var, int value)
{
    if (((dvar_t *)var)->current.integer != value)
        ((dvar_t *)var)->modified = 1;
    ((dvar_t *)var)->current.integer = value;
}
void Dvar_SetFloat(const dvar_t *var, float value) { ((dvar_t *)var)->current.value = value; }
void Dvar_SetBool(const dvar_t *var, unsigned char value) { ((dvar_t *)var)->current.enabled = value; }
int Cmd_Argc(void) { return argc; }
char *Cmd_Argv(int i) { return i < argc ? argv[i] : ""; }
void Cmd_AddCommand(const char *name, void (*run)(void))
{
    assert(commandCount < 4);
    commands[commandCount].name = name;
    commands[commandCount++].run = run;
}
void Com_DPrintf(const char *format, ...) { (void)format; }
void Com_Printf(const char *format, ...)
{
    size_t used = strlen(printed);
    va_list args;
    va_start(args, format);
    vsnprintf(printed + used, sizeof(printed) - used, format, args);
    va_end(args);
}
void Cod2x_PoseInit(void) { ++poses; }

static void run(const char *name, const char *dvar)
{
    argv[0] = (char *)name;
    argv[1] = (char *)dvar;
    argc = dvar ? 2 : 1;
    for (int i = 0; i < commandCount; ++i)
        if (!strcmp(commands[i].name, name)) {
            commands[i].run();
            return;
        }
    assert(!"command registered");
}

int main(void)
{
    dvar_t *mouse = (dvar_t *)Dvar_RegisterBool("m_enable", 1, 0x1000);
    dvar_t *game = (dvar_t *)Dvar_RegisterInt("g_cod2x", 0, 0, COD2X_REVISION, 0x18);
    dvar_t *join = (dvar_t *)Dvar_RegisterInt("ui_joinGametype", 3, 0, 12, 0x1001);
    dvar_t *whole = (dvar_t *)Dvar_RegisterInt("whole", 4, 0, 10, 0);
    dvar_t *part = add("part", 1, 0);
    part->current.value = 0.5f;

    Cod2x_InitClientControls();
    assert(poses == 1 && commandCount == 2);
    /* A page cannot choose cores or a priority: the names keep a config quiet. */
    const dvar_t *cores = Dvar_FindVar("com_affinity");
    assert(cores && cores->current.integer == -1 && cores->flags == 0x1001);
    assert(Dvar_FindVar("com_autoaffinity")->flags == 0x1001);
    assert(!Dvar_FindVar("r_autopriority")->current.enabled);

    /* A server turned the mouse off; the next connection turns it on, once. */
    Cod2x_FeaturesClientState(CA_DISCONNECTED);
    mouse->current.enabled = 0;
    Cod2x_FeaturesClientState(CA_CONNECTING);
    assert(!mouse->current.enabled);
    Cod2x_FeaturesClientState(CA_CONNECTED);
    assert(mouse->current.enabled);
    mouse->current.enabled = 0;
    Cod2x_FeaturesClientState(CA_CONNECTED);
    assert(!mouse->current.enabled);

    /* The server's changes are named when its version arrives, and the plain game's on entry. */
    printed[0] = 0;
    Dvar_SetInt(game, COD2X_REVISION);
    Cod2x_FeaturesClientState(CA_LOADING);
    assert(strstr(printed, "CoD2x: Changes turned on") && !strstr(printed, "older version"));
    printed[0] = 0;
    Cod2x_FeaturesClientState(CA_LOADING);
    assert(!printed[0]);
    Dvar_SetInt(game, COD2X_REVISION - 1);
    Cod2x_FeaturesClientState(CA_LOADING);
    assert(strstr(printed, "Server is running older version 1.4.") && strstr(printed, COD2X_RELEASE));
    /* Leaving the server ends its changes. */
    printed[0] = 0;
    Cod2x_FeaturesClientState(CA_DISCONNECTED);
    assert(game->current.integer == 0 && strstr(printed, "Changes turned off"));
    Cod2x_FeaturesClientState(CA_CONNECTED);
    printed[0] = 0;
    Cod2x_FeaturesClientState(CA_ACTIVE);
    assert(strstr(printed, "Changes turned off, using legacy CoD2 1.3"));

    Cod2x_IwdFrame(CA_ACTIVE);
    assert(join->current.integer == 3);
    Cod2x_IwdFrame(CA_DISCONNECTED);
    assert(join->current.integer == 0);

    run("increase", "whole");
    assert(whole->current.integer == 5);
    run("decrease", "whole");
    run("decrease", "whole");
    assert(whole->current.integer == 3);
    run("increase", "part");
    assert(part->current.value > 0.5f);
    printed[0] = 0;
    run("increase", "absent");
    assert(!strcmp(printed, "absent not found\n"));
    printed[0] = 0;
    run("decrease", NULL);
    assert(!strcmp(printed, "decrease <variablename> : increase value\n"));
    printed[0] = 0;
    run("increase", "m_enable");
    assert(!strcmp(printed, "m_enable is not an int or float\n"));

    printf("CoD2x client controls: pass\n");
    return 0;
}
