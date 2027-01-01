/* SV_Frame (src/PC/server_mp/sv_main_mp.c), compiled from the whole production
 * file: the check of the clients after each server frame. A dropped client
 * waits for sv_zombietime and then gives its slot back. The original skipped
 * test clients (bots) before that step, so the slot of a kicked bot was never
 * free again and a server with bots lost places for players. Test clients
 * send no packets, so a playing one must still be left alone by the timeout.
 * Engine services the file calls are small stand-ins; any other one aborts. */
#include "common_types.h"
#include "imports.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

extern void SV_Frame(int msec);

static int failures;

#define CHECK(expr)                                                        \
    do {                                                                   \
        if (!(expr)) {                                                     \
            fprintf(stderr, "%s:%d: failed: %s\n", __FILE__, __LINE__, #expr); \
            ++failures;                                                    \
        }                                                                  \
    } while (0)

enum { SLOTS = 8, FRAME = 50 };

serverStatic_t svs;
server_t sv;
void *imp_svs = &svs, *imp_sv = &sv;
int dvar_modifiedFlags;
static dvar_t maxClientsDvar, fps, timeoutDvar, zombieDvar, running, paused, serverPaused;
const dvar_t *sv_maxclients = &maxClientsDvar, *sv_fps = &fps, *sv_timeout = &timeoutDvar;
const dvar_t *sv_zombietime = &zombieDvar, *com_sv_running = &running;
const dvar_t *cl_paused = &paused, *sv_paused = &serverPaused;
static dvar_t zero;
const dvar_t *com_dedicated = &zero, *sv_mapname = &zero;
static LegacyHacks hacks;
static LegacyHacks *hacksPtr = &hacks;
void *imp_legacyHacks = &hacksPtr;
LegacyHacks *legacyHacks = &hacks;
static int timedOut;

void Com_Printf(const char *fmt, ...) { (void)fmt; }
void Com_DPrintf(const char *fmt, ...) { (void)fmt; }
void SV_ResetSkeletonCache(void) {}

void CL_FlushDebugData(int fromServer) { (void)fromServer; }
void G_Cod2xWallbangLabelsFrame(void) {}
void Sys_DiffInputFrame(void) {}
int Sys_DiffBotMove(void) { return 1; }
void Sys_StateHashFrame(void) {}
void G_RunFrame(int time) { (void)time; }
void Scr_SetLoading(int loading) { (void)loading; }
void SV_ArchiveSnapshot(void) {}
void SV_SendClientMessages(void) {}
void SV_MasterHeartbeat(const char *name) { (void)name; }
void SV_Cod2xFrame(void) {}
#if defined(COD2_CODX_147) && COD2_CODX_147
void SV_Cod2xRunScriptKicks(void) {}
#endif
void SV_DropClient(client_t *drop, const char *reason)
{
    CHECK(!strcmp(reason, "EXE_TIMEDOUT"));
    drop->state = 1;
    ++timedOut;
}

static void seconds(int count)
{
    for (int i = 0; i < count * 1000 / FRAME; ++i)
        SV_Frame(FRAME);
}

/* What SV_KickClientInternal leaves behind. */
static void kick(int slot)
{
    svs.clients[slot].state = 1;
    svs.clients[slot].lastPacketTime = svs.time;
}

int main(void)
{
    svs.clients = calloc(SLOTS, sizeof(client_t));
    maxClientsDvar.current.integer = SLOTS;
    fps.current.integer = 1000 / FRAME;
    timeoutDvar.current.integer = 40;
    zombieDvar.current.integer = 2;
    running.current.enabled = 1;
    svs.time = 100000;

    /* Slots 0 to 3: test clients. 4 and 5: players. 6 and 7: free. */
    for (int i = 0; i < 6; ++i) {
        svs.clients[i].state = 4;
        svs.clients[i].bIsTestClient = i < 4;
        svs.clients[i].lastPacketTime = svs.time;
    }

    /* A kicked test client and a kicked player both wait, then free their slots. */
    kick(1);
    kick(4);
    seconds(1);
    CHECK(svs.clients[1].state == 1 && svs.clients[4].state == 1);
    seconds(2);
    CHECK(svs.clients[4].state == 0);
    CHECK(svs.clients[1].state == 0 && "a kicked test client's slot is free again");
    CHECK(svs.clients[0].state == 4 && svs.clients[2].state == 4 && svs.clients[3].state == 4);

    /* Playing test clients send nothing and stay; a silent player is dropped. */
    seconds(60);
    CHECK(svs.clients[0].state == 4 && svs.clients[2].state == 4 && svs.clients[3].state == 4);
    CHECK(svs.clients[5].state == 0 && timedOut == 1);

    /* A test client still joining is not touched either. */
    svs.clients[1].state = 2;
    svs.clients[1].lastPacketTime = 0;
    seconds(60);
    CHECK(svs.clients[1].state == 2 && timedOut == 1);

    /* Dropped long after its last packet time (a script or the game drops it). */
    svs.clients[2].state = 1;
    seconds(1);
    CHECK(svs.clients[2].state == 0);

    if (failures) {
        fprintf(stderr, "%d checks failed\n", failures);
        return 1;
    }
    puts("test_clients: a kicked test client gives its slot back; playing ones are left alone");
    return 0;
}
