/* A new sv_maxclients during a match. The player slots are sized when a map
 * loads, and every server loop runs to the live value. A script's setCvar set
 * the value at once, and a value set at the console was applied by a
 * fast_restart, which keeps the slots: both sent the loops past the end.
 * Compiled from the whole production dvar.c, with the server's start, its map
 * change, its restart and the script function around it. */
#include "common_types.h"
#include "imports.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int failures;

#define CHECK(expr)                                                        \
    do {                                                                   \
        if (!(expr)) {                                                     \
            fprintf(stderr, "%s:%d: failed: %s\n", __FILE__, __LINE__, #expr); \
            ++failures;                                                    \
        }                                                                  \
    } while (0)

extern const dvar_t *Dvar_RegisterInt(const char *name, int value, int min, int max, int flags);
extern const dvar_t *Dvar_RegisterBool(const char *name, qboolean value, int flags);
extern const dvar_t *Dvar_RegisterString(const char *name, const char *value, int flags);
extern void Dvar_Init(void);
extern void Dvar_ClearModified(const dvar_t *dvar);
extern void Dvar_SetCommand(const char *dvarName, const char *string);

int dvarCount, dvar_modifiedFlags;
dvar_t *sortedDvars;
serverStatic_t svs;
server_t sv;
const dvar_t *sv_maxclients, *com_sv_running, *com_dedicated, *sv_gametype, *sv_serverid;
static size_t allocated;
static int spawned;
static const char *scriptName, *scriptValue;
static int frameTime = 1, serverIdValue;

void *imp_svs = &svs, *imp_sv = &sv, *imp_com_frameTime = &frameTime, *imp_sv_serverId_value = &serverIdValue;
void *imp_com_sv_running = &com_sv_running, *imp_sv_gametype = &sv_gametype, *imp_sv_maxclients = &sv_maxclients;
void *imp_sv_serverid = &sv_serverid;

void SV_SpawnServer(const char *server);
static dvar_t *SV_ImportedDvar(void *imported) { return *(dvar_t **)imported; }

void *Z_VirtualAllocInternal(int size) { allocated = (size_t)size / sizeof(client_t); return calloc(1, (size_t)size); }
void Z_VirtualFreeInternal(void *p) { free(p); }
void *Hunk_AllocateTempMemoryInternal(int size) { return malloc((size_t)size); }
void Hunk_FreeTempMemory(void *p) { free(p); }
void Com_Memset(void *p, const int v, int n) { memset(p, v, (size_t)n); }
void Com_Printf(const char *fmt, ...) { (void)fmt; }
void Com_PrintMessage(int channel, char *msg) { (void)channel; (void)msg; }
void Com_Error(int code, const char *fmt, ...) { fprintf(stderr, "Com_Error %d: %s\n", code, fmt); abort(); }

const char str_00219524[] = "off", str_00219528[] = "on";
char *CopyStringInternal(const char *s) { return strdup(s); }
void *Z_MallocInternal(int size) { return malloc((size_t)size); }
void Z_FreeInternal(void *p) { free(p); }
int I_stricmp(const char *a, const char *b) { return strcasecmp(a, b); }
int stricmp(const char *a, const char *b) { return strcasecmp(a, b); }
int ___tolower(int c) { return c >= 'A' && c <= 'Z' ? c + 32 : c; }
void I_strncpyz(char *out, const char *s, int size) { snprintf(out, (size_t)size, "%s", s); }
char I_CleanChar(int c) { return (char)c; }
/* The character table dvar.c reads to check a name: every character is a letter. */
static int letters[13 + 128];
void *__DefaultRuneLocale = letters;
void Dvar_AddCommands(void) {}
void Cmd_AddCommand(const char *name, void (*command)(void)) { (void)name; (void)command; }
void Cmd_SetAutoComplete(const char *name, const char *dir, const char *ext) { (void)name; (void)dir; (void)ext; }
char *va(const char *format, ...) { (void)format; return ""; }
void SV_SetGametype(void) {}
int G_GetSavePersist(void) { return 0; }
void G_SetSavePersist(int save) { (void)save; }
void FS_ConvertPath(char *name) { (void)name; }
void SV_InitDvar(void) {}
void SV_InitArchivedSnapshot(void) {}
void SV_RunFrame(void) {}
void SV_AddServerCommand(client_t *client, svscmd_type type, const char *cmd) { (void)client; (void)type; (void)cmd; }
const char *ClientConnect(int number, unsigned int id) { (void)number; (void)id; return NULL; }
void SV_ClientEnterWorld(client_t *client, const dvar_t *(*cmd)[4]) { (void)client; (void)cmd; }

/* The script's arguments. */
const char *Scr_GetString(unsigned int index) { return index ? scriptValue : scriptName; }
int Scr_GetType(unsigned int index) { (void)index; return 2; }
unsigned int Scr_GetNumParam(void) { return 2; }

void SV_RestartGameProgs(qboolean savepersist);
const char *Dvar_GetString(const char *dvarName);
void Dvar_SetSizedLimit(const char *dvarName, int limit);
void GScr_SetDvar(void);
void SV_SendServerCommand(client_t *client, svscmd_type type, const char *fmt, ...);
void SV_DropClient(client_t *client, const char *reason);
#include "max_clients_source.h"

/* What a map load does here: the slots change, then the game starts and registers its settings. */
void SV_SpawnServer(const char *server) { (void)server; ++spawned; SV_ChangeMaxClients(); }
void SV_RestartGameProgs(qboolean savepersist)
{
    (void)savepersist;
    Dvar_RegisterInt("sv_maxclients", 20, 1, 0x40, 0x1025); /* G_RegisterDvars */
}

/* What a server frame does with the slots. */
static void walk(void)
{
    CHECK((size_t)sv_maxclients->current.integer <= allocated);
    for (int i = 0; i < sv_maxclients->current.integer && (size_t)i < allocated; ++i)
        CHECK(svs.clients[i].state == 0 || svs.clients[i].state == 4);
}

static void script(const char *value) { scriptName = "sv_maxclients"; scriptValue = value; GScr_SetDvar(); }

int main(void)
{
    for (int i = 0; i < 128; ++i)
        letters[13 + i] = 0x500;
    Dvar_Init();
    com_dedicated = Dvar_RegisterInt("dedicated", 0, 0, 2, 0);
    com_sv_running = Dvar_RegisterBool("sv_running", 0, 0);
    sv_gametype = Dvar_RegisterString("g_gametype", "dm", 0x1024);
    sv_serverid = Dvar_RegisterInt("sv_serverid", 0, -2147483647, 2147483647, 0);
    Dvar_RegisterString("mapname", "mp_test", 0);
    sv_maxclients = Dvar_RegisterInt("sv_maxclients", 20, 1, 0x40, 0x1025);

    /* Before a server runs nothing is sized and a script-side value applies at once. */
    script("12");
    CHECK(sv_maxclients->current.integer == 12);
    script("8");
    SV_Startup();
    CHECK(allocated == 8);
    svs.clients[2].state = 4;
    walk();

    /* Lower and back up to the slots there are: at once, as before. */
    script("5");
    CHECK(sv_maxclients->current.integer == 5);
    script("8");
    CHECK(sv_maxclients->current.integer == 8);

    /* More than there are: not now, but from the next map on. */
    script("64");
    walk();
    SV_SpawnServer("mp_test");
    CHECK(sv_maxclients->current.integer == 64 && allocated == 64 && svs.clients[2].state == 4);
    walk();

    /* The console's value waits as well, and a restart that keeps the slots must not apply it. */
    script("8");
    SV_SpawnServer("mp_test");
    Dvar_SetCommand("sv_maxclients", "4");
    SV_SpawnServer("mp_test");
    CHECK(sv_maxclients->current.integer == 4 && allocated == 4);
    Dvar_SetCommand("sv_maxclients", "32");
    walk();
    spawned = 0;
    SV_MapRestart(1);
    walk();
    CHECK(spawned == 1 && sv_maxclients->current.integer == 32 && allocated == 32);

    /* An ordinary fast restart stays one. */
    Dvar_ClearModified(sv_maxclients);
    spawned = 0;
    SV_MapRestart(1);
    CHECK(spawned == 0);
    walk();
    return failures ? 1 : 0;
}
