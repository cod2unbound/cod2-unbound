/* Plays a match for the record of the last minute (src/PC/qcommon/last_minute.c), with a telling word in
 * every place that holds a private one. last_minute.py reads what was kept. */
#include "common_types.h"
#include "imports.h"
#include <assert.h>
#include <pthread.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <sys/stat.h>
#include <sys/wait.h>

clientConnection_t clientConnections[1];
clientStatic_t cls;
static clientActive_t active;
const clientActive_t *cl = &active;
static LegacyHacks legacy;
LegacyHacks *legacyHacks = &legacy;
static dvar_t home;
const dvar_t *fs_homepath = &home;
static int milliseconds = 500;
int Sys_Milliseconds(void) { return milliseconds; }
int MatchSummary_Window(void) { return 3; }
#include "../../src/PC/qcommon/last_minute.c"

#define TELLING "Tellingname tellingpass 192.0.2.77:28960 /Users/tellinguser/x 0000-0000-0000-0000-86D3"

static void frames(int count, int msec)
{
    while (count--) {
        milliseconds += msec;
        LastMinute_Frame(milliseconds, msec);
    }
}
static void state(int value)
{
    clientConnections[0].state = value;
    frames(1, 4);
}
static void tell(char *place, size_t size) { snprintf(place, size, "%s", TELLING); }
static void join(void)
{
    tell(clientConnections[0].serverMessage, sizeof(clientConnections[0].serverMessage));
    tell(clientConnections[0].serverCommands[0], sizeof(clientConnections[0].serverCommands[0]));
    tell(clientConnections[0].reliableCommands[0], sizeof(clientConnections[0].reliableCommands[0]));
    tell(cls.servername, sizeof(cls.servername));
    tell(legacy.cl_downloadName, sizeof(legacy.cl_downloadName));
    tell(active.gameState.stringData, sizeof(active.gameState.stringData));
    state(CA_CONNECTING); state(CA_CHALLENGING); state(CA_CONNECTED);
    /* One file from the game, then one from the web. */
    tell(clientConnections[0].downloadName, sizeof(clientConnections[0].downloadName));
    legacy.cl_downloadSize = 5000;
    for (legacy.cl_downloadCount = 0; legacy.cl_downloadCount < 5000; legacy.cl_downloadCount += 1000) frames(1, 8);
    frames(1, 8);
    legacy.cl_downloadCount = 0; legacy.cl_downloadSize = 700; cls.wwwDlInProgress = 1; frames(2, 8);
    legacy.cl_downloadCount = 700; frames(1, 8);
    clientConnections[0].downloadName[0] = 0; cls.wwwDlInProgress = 0; frames(1, 8);
    LastMinute_MapLoad();
    state(CA_LOADING); milliseconds += 900; frames(1, 900); state(CA_PRIMED);
    active.serverTimeDelta = 70000;
    state(CA_ACTIVE);
}
/* Twenty snapshots a second. The one that is late comes 100 ms after its time. */
static void play(int seconds, int players)
{
    for (int i = 0; i < seconds * 20; ++i) {
        const int late = i % 100 == 99 ? 100 : 0;
        frames(5, (50 + late) / 5);
        active.oldSnapServerTime = active.snap.serverTime;
        active.snap.serverTime += 50;
        active.snap.numClients = players + (i % 200 == 150);
        if (i % 50 == 0) ++active.serverTimeDelta;
        LastMinute_Packet(i % 100 == 50 ? 2 : 0);
        LastMinute_Snapshot(40, 1);
        if (late) { milliseconds -= late; }
    }
}
static int stop;
static void *game(void *unused)
{
    (void)unused;
    while (!__atomic_load_n(&stop, __ATOMIC_RELAXED)) {
        clientConnections[0].state = clientConnections[0].state == CA_CONNECTED ? CA_LOADING : CA_CONNECTED;
        frames(1, 1);
    }
    return NULL;
}
static void crash(int number) { LastMinute_Crash(); signal(number, SIG_DFL); raise(number); }

int main(int argc, char **argv)
{
    assert(argc == 3);
    const char *name = argv[1];
    home.current.string = argv[2];
    LastMinute_Frame(1, 1); /* before the start: nothing, as in a dedicated game */
    LastMinute_Error(1, TELLING);
    LastMinute_Crash();
    LastMinute_Init();
    if (!strcmp(name, "cost")) {
        struct timespec a, b;
        join(); play(2, 12);
        for (int run = 0; run < 3; ++run) {
            clock_gettime(CLOCK_MONOTONIC, &a);
            for (int i = 0; i < 10000000; ++i) LastMinute_Frame(milliseconds += (i & 3) == 0, 3);
            clock_gettime(CLOCK_MONOTONIC, &b);
            printf("a frame costs %.1f ns\n", ((b.tv_sec - a.tv_sec) * 1e9 + (b.tv_nsec - a.tv_nsec)) / 1e7);
        }
        return 0;
    }
    join();
    if (!strcmp(name, "torn")) {
        pthread_t thread;
        pthread_create(&thread, NULL, game, NULL);
        for (int i = 0; i < 4000; ++i) LastMinute_Freeze();
        __atomic_store_n(&stop, 1, __ATOMIC_RELAXED);
        pthread_join(thread, NULL);
        /* A crash in the middle of a line leaves it out. */
        Minute_Begin(milliseconds, "TORN");
        LastMinute_Freeze();
        return 0;
    }
    if (!strcmp(name, "quit")) {
        play(5, 12);
        LastMinute_Error(3, "EXE_DISCONNECTED_FROM_SERVER"); /* the player's own */
        state(CA_DISCONNECTED);
        LastMinute_Error(6, TELLING);                        /* a menu text */
        LastMinute_Error(1, TELLING);                        /* in the menu, without a connection */
        return 0;
    }
    if (!strcmp(name, "crash")) {
        play(75, 12);
        signal(SIGSEGV, crash);
        raise(SIGSEGV);
    }
    if (!strcmp(name, "reasons")) {
        static const char *const texts[] = {"EXE_ERR_SERVER_TIMEOUT", "EXE_ERR_NOT_FOUND\x15" TELLING,
            "\x15script runtime error\n(see console for details)\n" TELLING, "Download failure while getting '" TELLING "'\n"};
        static const int codes[] = {1, 1, 5, 1};
        play(1, 12);
        LastMinute_ServerReason("EXE_PLAYERKICKED");
        LastMinute_Error(2, "You were dropped: " TELLING);
        for (int i = 0; i < 4; ++i) LastMinute_Error(codes[i], texts[i]);
        return 0;
    }
    /* A whole evening: more errors than files, each with somebody else's words. */
    for (int i = 0; i < 8; ++i) {
        play(150, 12);
        frames(3, 250);
        LastMinute_ServerReason(TELLING);
        LastMinute_Error(2, TELLING);
        state(CA_DISCONNECTED); frames(2, 4);
        sleep(i == 0); /* the first file is the oldest by its date */
        join();
    }
    return 0;
}
