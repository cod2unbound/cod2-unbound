/* Run by key_wait.py. A player asks for a challenge again and again, as the game does, while the key
 * server says nothing. */
#include "PC/qcommon/port_debug.h" /* the developers' lines, as this build has them */
#undef NDEBUG
#include <assert.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <strings.h>
#include "com_random.h"
#include "cod2_platform.h" /* which build this is, and so which code of the server's files it takes */

typedef unsigned char byte, Bool;
typedef int qboolean, fileHandle_t;
typedef struct { struct { unsigned char enabled; int integer; float value; const char *string; } current; } dvar_t;
typedef struct { byte *data; int cursize; } msg_t;
typedef struct client_t client_t;
typedef struct entityState_t entityState_t;
typedef struct cachedSnapshot_t cachedSnapshot_t;
typedef struct netProfileInfo_t netProfileInfo_t;
typedef struct serverStatic_t serverStatic_t;
#include "key_wait_types.h"

#ifndef COD2_CODX
#define COD2_CODX 0
#endif
#if COD2_CODX
#define EDITION "cod2x"
enum { STOCK = 0 };
#elif MAC_RULES /* key_wait.py says so */
#define EDITION "mac"
enum { STOCK = 1 };
int cod2_native_trace_enabled;
#else
#define EDITION "stock"
enum { STOCK = 1 };
#endif

serverStatic_t svs;
void *imp_svs = &svs;
static netadr_t adr = {.type = NA_BOT}; /* not looked up yet */
static dvar_t off, kickBanTime;
static const dvar_t *offPointer = &off, *kickPointer = &kickBanTime;
void *imp_net_lanauthorize = &offPointer, *imp_sv_kickBanTime = &kickPointer;
const dvar_t *com_dedicated = &off, *sv_packet_info = &off;
static const netadr_t guest = {NA_IP, {8, 7, 6, 5}, 100}, second = {NA_IP, {9, 9, 9, 9}, 7},
                      home = {NA_IP, {192, 168, 1, 6}, 100}, relay = {NA_IP, {8, 9, 6, 5}, 100};
static int inReach = 1, asked, argc, lines;
static char words[8][64], said[4096], question[4096]; /* the last line a player got, and the key server */

int Web_KeyServerInReach(void) { return inReach; }
int Web_FromMatchAddress(netadr_t from) { return from.type == NA_IP && !memcmp(from.ip, relay.ip, 4); }
int Dvar_GetInt(const char *name) { return 0; }
Bool Dvar_GetBool(const char *name) { return 0; }
const dvar_t *Dvar_RegisterString(const char *name, const char *value, unsigned short flags)
{
    static dvar_t none;
    none.current.string = "";
    return &none;
}
qboolean NET_CompareBaseAdr(netadr_t a, netadr_t b) { return a.type == b.type && !memcmp(a.ip, b.ip, 4); }
qboolean NET_CompareAdr(netadr_t a, netadr_t b) { return NET_CompareBaseAdr(a, b) && a.port == b.port; }
qboolean Sys_IsLANAddress(netadr_t a) { return a.ip[0] == 192 && a.ip[1] == 168; }
const char *NET_AdrToString(netadr_t a) { return "address"; }
/* As Sys_StringToAdr gives it in the browser. */
qboolean NET_StringToAdr(const char *name, netadr_t *a)
{
    assert(!strcmp(name, "cod2master.activision.com"));
    *a = (netadr_t){NA_IP, {192, 0, 2, 2}, 0};
    return 1;
}
Bool NET_OutOfBandPrint(netsrc_t sock, netadr_t to, const char *data)
{
    if (NET_CompareAdr(to, svs.authorizeAddress)) {
        assert(!strncmp(data, "getIpAuthorize ", 15));
        snprintf(question, sizeof(question), "%s", data);
        ++asked;
    } else
        snprintf(said, sizeof(said), "%s", data);
    return 1;
}
const char *va(const char *format, ...)
{
    static char text[4096];
    va_list args;
    va_start(args, format);
    vsnprintf(text, sizeof(text), format, args);
    va_end(args);
    return text;
}
int Com_sprintf(char *out, int size, const char *format, ...)
{
    va_list args;
    va_start(args, format);
    int used = vsnprintf(out, size, format, args);
    va_end(args);
    return used;
}
void Com_Printf(const char *format, ...) { ++lines; }
void Com_DPrintf(const char *format, ...) {}
void I_strncpyz(char *out, const char *text, int size) { snprintf(out, size, "%s", text); }
int I_stricmp(const char *a, const char *b) { return strcasecmp(a, b); }
int I_strnicmp(const char *a, const char *b, int count) { return strncasecmp(a, b, count); }
void MSG_BeginReading(msg_t *msg) {}
int MSG_ReadLong(msg_t *msg) { return -1; }
char *MSG_ReadStringLine(msg_t *msg) { return (char *)msg->data; }
void SV_Netchan_AddOOBProfilePacket(int size) {}
void SV_Cmd_TokenizeString(const char *text)
{
    argc = sscanf(text, "%63s %63s %63s %63s %63s", words[0], words[1], words[2], words[3], words[4]);
}
int SV_Cmd_Argc(void) { return argc; }
char *SV_Cmd_Argv(int n) { return n < argc ? words[n] : ""; }
void PB_HandleServerOobPacket(netadr_t *from, msg_t *msg) {}
void SV_VoicePacket(netadr_t from, msg_t *msg) {}
void SVC_Status(netadr_t from) {}
void SVC_Info(netadr_t from) {}
void SVC_RemoteCommand(netadr_t from, msg_t *msg) {}
void SV_DirectConnect(netadr_t from) {}
static qboolean SV_IsBannedGuid(int guid) { return 0; }
#if COD2_CODX
int SV_Cod2xIsMasterAddress(netadr_t from) { return 0; }
int SV_Cod2xCracked(void) { return 0; }
int SV_Cod2xHostAdmission(void) { return 1; }
void SV_Cod2xStoreChallengeDigest(int slot, const challenge_t *challenge, const char *digest) {}
void SV_Cod2xStoreAuthorization(int slot, const challenge_t *challenge, const char *reason) {}
void SV_Cod2xShowPacket(int sending, netadr_t address, const char *data, int size, int length) {}
#endif

const netadr_t *SV_MasterAddress(void);
void SV_GetChallenge(netadr_t from);
#include "key_wait_source.h"

static void receive(netadr_t from, const char *line)
{
    msg_t msg = {.data = (byte *)line, .cursize = (int)strlen(line)};
    said[0] = 0;
    SV_ConnectionlessPacket(from, &msg);
}
/* A server that starts now, as SV_Startup leaves it. */
static void start(int reach)
{
    memset(&svs, 0, sizeof(svs));
    svs.time = 1000;
    begin(&svs);
    inReach = reach;
    asked = 0;
}
/* Milliseconds until the player is let in. Until then nothing at all is said to them, so their game goes on
 * showing "Awaiting challenge..." with its count, and each time the key server is asked again. */
static int wait_of(netadr_t from)
{
    int began = svs.time;
    for (;; svs.time += 500) {
        int before = asked;
        receive(from, "getchallenge 0 digest");
        if (said[0]) {
            assert(!strncmp(said, "challengeResponse ", 18) && asked == before);
            return svs.time - began;
        }
        assert(asked == before + 1);
        assert(svs.time - began < 3600000);
    }
}
static void answer(netadr_t player, const char *word)
{
    for (int i = 0; i < 1024; ++i)
        if (NET_CompareAdr(svs.challenges[i].adr, player)) {
            char line[128];
            snprintf(line, sizeof(line), "ipAuthorize %d %s", svs.challenges[i].challenge, word);
            receive(svs.authorizeAddress, line);
            return;
        }
    assert(!"the player asked before");
}
static void is(const char *what, int got, int wanted)
{
    printf("%s: %s: %.1f s\n", EDITION, what, got / 1000.0);
    if (got != wanted) {
        printf("expected %.1f s\n", wanted / 1000.0);
        exit(1);
    }
}

/* Whether the question about this player names their key's hash. */
static int names_key(netadr_t from, const char *hash)
{
    char line[128], end[80];
    snprintf(line, sizeof(line), "getchallenge 0 %s", hash);
    snprintf(end, sizeof(end), " PB \"%s\"", hash);
    question[0] = 0;
    receive(from, line);
    assert(question[0]);
    return strlen(question) > strlen(end) && !strcmp(question + strlen(question) - strlen(end), end);
}

/* Anyone can send packets, and a match keeps its log for its host. */
static void flood(void)
{
    start(1);
    lines = 0;
    for (int i = 0; i < 1000; ++i)
        receive(guest, "nonsense from a stranger");
    printf("%s: 1000 packets, %d lines in the log\n", EDITION, lines);
    assert(!lines);
}
/* The number a player gets comes from the game's own random numbers. */
static void number(void)
{
    start(1);
    Com_CrtSrand(1);
    receive(home, "getchallenge 0 digest");
    unsigned seed = 1, high = (seed = seed * 214013 + 2531011) >> 16 & 32767,
             low = (seed = seed * 214013 + 2531011) >> 16 & 32767;
    assert((unsigned)svs.challenges[0].challenge == (high << 16 ^ low ^ 1000));
}

int main(void)
{
    flood();
    number(); /* before any other question has drawn a number: CoD2x has numbers of its own */

#define HASH "7e3a57737a63f8e04d060cebec18fe1d"
    /* CoD2x sends every player's on. The plain game's page does for players in other browsers only, who
     * share the relay's address, and only what can be a hash. The Mac never does. */
    start(1);
    assert(names_key(relay, HASH) == (COD2_CODX || COD2_HOSTED) && names_key(guest, HASH) == COD2_CODX);
    if (STOCK)
        assert(!names_key(relay, HASH "0") && !names_key(relay, "7e3x") && !names_key(relay, "\"") && !names_key(relay, ""));

    /* CoD2x lets a player in after five seconds everywhere. The plain game waits. */
    int five = 5500;

    start(1);
    is("silent since the match began", wait_of(guest), STOCK ? 1200500 : five);
    is("the next player, when it has been silent that long", wait_of(second), STOCK ? 7500 : five);

    /* One word from the key server, and the 20 minutes begin again. */
    receive(second, "getchallenge 0 digest");
    svs.challenges[0].connected = svs.challenges[1].connected = 1;
    netadr_t third = second;
    third.port = 8;
    receive(third, "getchallenge 0 digest");
    svs.time += 500;
    answer(third, "deny BAD_CDKEY");
    assert(!strcmp(said, "needcdkey"));
    is("after its last word", wait_of((netadr_t){NA_IP, {7, 7, 7, 7}, 9}), STOCK ? 1200500 : five);

    /* A key server that answers lets a player in at once, or tells them why not. */
    start(1);
    receive(guest, "getchallenge 0 digest");
    assert(!said[0] && asked == 1);
    answer(guest, "accept KEY_IS_GOOD 123");
    assert(!strncmp(said, "challengeResponse ", 18));

    /* A short ban goes by the key server's number, for five minutes. The plain game asks for it here. */
    kickBanTime.current.value = 300;
    netadr_t first = relay, other = relay;
    other.port = 101;
    for (int minutes = 0; STOCK && minutes < 6; minutes += 5) {
        start(1);
        svs.tempBans[0].guid = 77;
        svs.tempBans[0].banTime = svs.time;
        svs.time += minutes * 60000 + 1;
        receive(first, "getchallenge 0 " HASH);
        receive(other, "getchallenge 0 0a0a87bc6a8396856b036abccd2acff1");
        answer(first, "accept KEY_IS_GOOD 77");
        assert(!strcmp(said, "error\n\x15You are temporarily banned from this server") == !minutes);
        answer(other, "accept KEY_IS_GOOD 78");
        assert(!strncmp(said, "challengeResponse ", 18));
    }

    /* Only the key server itself can end the silence. */
    start(1);
    receive(second, "ipAuthorize 1 accept KEY_IS_GOOD 123");
    svs.time += 1200001;
    receive(guest, "ipAuthorize 1 accept KEY_IS_GOOD 123");
    is("a stranger's word does not count", wait_of(guest), STOCK ? 7500 : five);

#if COD2_HOSTED
    /* The relay for the home network has no way to the key server. */
    start(0);
    is("a relay that passes no questions on", wait_of(guest), five);
#endif
    start(0);
    is("a player at home", wait_of(home), 0);
    start(1);
    is("a player at home, with the site's relay", wait_of(home), 0);

    printf("%s: the wait for the key server passes\n", EDITION);
    return 0;
}
