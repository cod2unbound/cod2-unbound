/* Who may join a CoD2x match that a page hosts: the checks, bans, key answers and identity store
 * of the desktop's host, in the browser build.
 * Run with emcc -O2 -UNDEBUG -DWEB_BUILD=1 -DCOD2_CODX=1 -DCOD2_FEATURE_SCRIPT_NET=1
 * -DCOD2_FEATURE_NET_HARDENING=1 -w -Isrc -Isrc/headers -Isrc/PC/qcommon -Isrc/web/seams -I.
 * tests/browser/cod2x_host.c -sERROR_ON_UNDEFINED_SYMBOLS=0 -o host.js && node host.js */
#include "PC/server_mp/sv_client_mp.c"
#include "PC/server_mp/cod2x_server.c"
#include <assert.h>
#include <stdarg.h>
#include <stdio.h>

#define HWID "c0d2eb1a8e673add27345704a1fc6033" /* tests/browser/cod2x_player_identity.json */
#define OTHER "c0d2eb00000000000000000000000001"
#define DIGEST "00112233445566778899aabbccddeeff"
#define OLDER_VERSION "error\nEXE_SERVER_IS_DIFFERENT_VER\x15" COD2X_RELEASE

serverStatic_t svs;
void *imp_svs = &svs;
static client_t clients[2];
static gentity_t entities[2];
static dvar_t maxClients, zero, kickBanTime, privatePassword, none;
const dvar_t *sv_maxclients = &maxClients;
static const dvar_t *zeroPointer = &zero, *kickPointer = &kickBanTime, *passwordPointer = &privatePassword;
void *imp_net_lanauthorize = &zeroPointer, *imp_sv_reconnectlimit = &zeroPointer;
void *imp_sv_minPing = &zeroPointer, *imp_sv_maxPing = &zeroPointer, *imp_com_dedicated = &zeroPointer;
void *imp_sv_privateClients = &zeroPointer, *imp_sv_privatePassword = &passwordPointer;
void *imp_sv_kickBanTime = &kickPointer;
static dvar_t cracked, packets, hideIp;
static int revision = COD2X_REVISION, argc, joined, banFile;
static const char *argv[8];
static char packet[4096], bans[64], printed[4096];
static netadr_t recipient;
static const netadr_t guest = {NA_IP, {8, 7, 6, 5}, 100}, relay = {NA_IP, {8, 9, 6, 5}, 100},
                      authority = {NA_IP, {10, 0, 0, 2}, 123};

int Cod2x_ServerGameVersion(void) { return revision; }
const char *Cod2x_HostRelease(void) { return COD2X_RELEASE; }
void SV_Cod2xMatchInit(void) {}
void G_Cod2xWallbangInit(void) {}
/* When the search finds no ban list, the game looks where it writes one. There is none there either. */
static dvar_t home = {.current.string = "/home"};
const dvar_t *fs_homepath = &home;
char fs_gamedir[256] = "main";
int fs_loadStack;
void FS_BuildOSPath(const char *base, const char *game, const char *name, char *path, size_t capacity)
{
    assert(base == home.current.string && game == fs_gamedir);
    assert(strlen(name) < capacity);
    strcpy(path, name);
}
FILE *FS_FileOpen(const char *path, const char *mode)
{
    assert(!strcmp(path, "ban.txt") && !strcmp(mode, "rb"));
    return NULL;
}
const dvar_t *Dvar_RegisterString(const char *name, const char *value, unsigned short flags)
{
    none.current.string = "";
    return &none;
}
const dvar_t *Dvar_RegisterBool(const char *name, unsigned char value, unsigned short flags)
{
    return !strcmp(name, "sv_cracked") ? &cracked : !strcmp(name, "showPacketStrings") ? &packets : &hideIp;
}
void Cmd_AddCommand(const char *name, xcommand_t run) { assert(!strcmp(name, "unbanAll")); }
Bool Dvar_GetBool(const char *name) { return 0; }
int Dvar_GetInt(const char *name) { return 0; }
qboolean NET_CompareBaseAdr(netadr_t a, netadr_t b) { return a.type == b.type && !memcmp(a.ip, b.ip, 4); }
qboolean NET_CompareAdr(netadr_t a, netadr_t b) { return NET_CompareBaseAdr(a, b) && a.port == b.port; }
qboolean NET_IsLocalAddress(netadr_t a) { return a.type == NA_LOOPBACK || a.type == NA_BOT; }
qboolean Sys_IsLANAddress(netadr_t a) { return NET_IsLocalAddress(a); }
const char *NET_AdrToString(netadr_t a) { return "address"; }
Bool NET_OutOfBandPrint(netsrc_t sock, netadr_t to, const char *data)
{
    recipient = to;
    snprintf(packet, sizeof(packet), "%s", data);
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
void Com_Printf(const char *format, ...)
{
    va_list args;
    va_start(args, format);
    vsnprintf(printed, sizeof(printed), format, args);
    va_end(args);
}
void Com_DPrintf(const char *format, ...) {}
char *SV_Cmd_Argv(int n) { return (char *)(n < argc ? argv[n] : ""); }
int SV_Cmd_Argc(void) { return argc; }
int I_stricmp(const char *a, const char *b) { return strcasecmp(a, b); }
void I_strncpyz(char *out, const char *text, int size) { snprintf(out, size, "%s", text); }
char *Info_ValueForKey(const char *info, const char *key)
{
    static char values[4][128];
    static int turn;
    char *value = values[turn++ & 3], find[64];
    snprintf(find, sizeof(find), "\\%s\\", key);
    const char *at = strstr(info, find);
    value[0] = 0;
    if (at) {
        size_t used = 0;
        for (at += strlen(find); *at && *at != '\\' && used < 127; ++at)
            value[used++] = *at;
        value[used] = 0;
    }
    return value;
}
int NetHardening_PasswordMatches(const char *sent, const char *wanted) { return 0; }
int FS_ReadFile(const char *name, void **file)
{
    if (!banFile)
        return -1;
    *file = bans;
    return strlen(bans);
}
void FS_FreeFile(void *file) {}
const char *Com_Parse(const char **text)
{
    static char word[64];
    size_t used = 0;
    while (**text && **text <= ' ') ++*text;
    while (**text > ' ' && used < 63) word[used++] = *(*text)++;
    word[used] = 0;
    return word;
}
void Com_SkipRestOfLine(const char **text)
{
    while (**text && *(*text)++ != '\n') {}
}
int Web_FromMatchAddress(netadr_t from) { return NET_CompareBaseAdr(from, relay); }
gentity_t *SV_GentityNum(int n) { return &entities[n]; }
unsigned int Scr_AllocArray(void) { return 1; }
void Netchan_Setup(netsrc_t sock, netchan_t *chan, netadr_t from, int qport)
{
    chan->remoteAddress = from;
    chan->qport = qport;
}
char *ClientConnect(int client, int id)
{
    ++joined;
    return NULL;
}
/* A player who comes back takes the old place, which is cleared first. */
Bool SV_Loaded(void) { return 1; }
void ClientDisconnect(int client) {}
int Cod2x_CrtRand(void) { return rand() & 0x7fff; }
void SV_SetUserinfo(int client, const char *text)
{
    snprintf(clients[client].userinfo, sizeof(clients[client].userinfo), "%s", text);
}
void SV_FreeClientScriptId(client_t *client) {}
void SV_Heartbeat_f(void) {}
void ClientUserinfoChanged(int client) {}

static void fresh(void)
{
    memset(&svs, 0, sizeof(svs));
    memset(clients, 0, sizeof(clients));
    SV_Cod2xClearIdentities();
    svs.clients = clients;
    svs.time = 1000;
    svs.authorizeAddress = authority;
    maxClients.current.integer = 2;
    kickBanTime.current.value = 10;
    privatePassword.current.string = "";
    packet[0] = 0;
    joined = banFile = 0;
    cracked.current.enabled = 0;
}
static int channel = 20;
static void visit(netadr_t from, int protocol, int version, const char *hwid)
{
    static char info[512];
    snprintf(info, sizeof(info), "\\protocol\\%d\\protocol_cod2x\\%d\\cl_hwid2\\%s\\challenge\\19\\qport\\%d"
             "\\name\\guest\\snaps\\20\\rate\\25000", protocol, version, hwid, channel);
    svs.challenges[5].adr = from;
    svs.challenges[5].challenge = 19;
    svs.challenges[5].guid = 123;
    svs.challenges[5].pingTime = 7;
    argc = 2;
    argv[0] = "connect";
    argv[1] = info;
    packet[0] = 0;
    SV_DirectConnect(from);
}
static void refuses(int protocol, int version, const char *hwid, const char *answer)
{
    fresh();
    visit(guest, protocol, version, hwid);
    if (joined || strcmp(packet, answer)) {
        printf("joined %d, answer: %s\n", joined, packet);
        assert(!"refused with this answer");
    }
}
/* Two games join from one address, before the first of them has the map. */
static int together(netadr_t from)
{
    fresh();
    visit(from, 118, COD2X_REVISION, HWID);
    assert(joined == 1 && clients[0].state == 2);
    from.port = 200;
    channel = 21;
    visit(from, 118, COD2X_REVISION, OTHER);
    channel = 20;
    return joined;
}
static void answered(const char *status, const char *reason)
{
    argc = 5;
    argv[0] = "ipAuthorize";
    argv[1] = "19";
    argv[2] = status;
    argv[3] = reason;
    argv[4] = "123";
    packet[0] = 0;
    SV_AuthorizeIpPacket(authority);
}

static void joining(void)
{
    /* The right identity: the player is known by it, not by the key server's number. */
    fresh();
    visit(guest, 118, COD2X_REVISION, HWID);
    assert(joined == 1 && !strcmp(packet, "connectResponse"));
    assert(clients[0].guid == SV_Cod2xHwidGuid(HWID) && clients[0].guid != 123);
    assert(!strcmp(SV_Cod2xClientHwid(0), HWID));
    /* Settings that come later, with another player's identity or none, change nothing about who this is. */
    const char *later[] = {"\\name\\guest\\cl_hwid2\\" OTHER, "\\name\\guest"};
    for (int i = 0; i < 2; ++i) {
        argc = 2;
        argv[0] = "userinfo";
        argv[1] = later[i];
        SV_UpdateUserinfo_f(&clients[0]);
        assert(!strcmp(clients[0].userinfo, later[i]) && !strcmp(SV_Cod2xClientHwid(0), HWID));
        assert(clients[0].guid == SV_Cod2xHwidGuid(HWID));
    }
    /* The next one in this place is somebody else. */
    svs.time += 10000;
    visit(guest, 118, COD2X_REVISION, OTHER);
    assert(joined == 2 && !strcmp(SV_Cod2xClientHwid(0), OTHER) && !SV_Cod2xClientHwid(1)[0]);
    /* A newer CoD2x plays by this host's rules. */
    fresh();
    visit(guest, 118, COD2X_REVISION + 1, HWID);
    assert(joined == 1);

    /* An old version, the plain game, other games, and a missing or damaged identity. */
    refuses(118, COD2X_REVISION - 1, HWID, OLDER_VERSION "\n\nUpdate CoD2x to version " COD2X_RELEASE " or above\n");
    refuses(118, 0, HWID, OLDER_VERSION "\n\nDownload CoD2x at:\nhttp://cod2x.me/\n");
    refuses(115, COD2X_REVISION, HWID, OLDER_VERSION "\n\nYour version is 1.0\nYou need version 1.3 and CoD2x\n");
    refuses(120, COD2X_REVISION, HWID, OLDER_VERSION "\n\nYour CoD2 version is unknown\n");
    refuses(118, COD2X_REVISION, "", "error\n\x15You have invalid HWID2");
    refuses(118, COD2X_REVISION, "c0d2eb", "error\n\x15You have invalid HWID2");
    refuses(118, COD2X_REVISION, HWID "0", "error\n\x15You have invalid HWID2");

    /* Whoever never asked for a challenge gets no answer. */
    fresh();
    svs.challenges[5].challenge = 0;
    static char info[] = "\\protocol\\118\\protocol_cod2x\\6\\cl_hwid2\\" HWID "\\challenge\\19\\qport\\20";
    argc = 2;
    argv[1] = info;
    SV_DirectConnect(guest);
    assert(!joined && !packet[0]);

    /* One address has one unfinished connection, but the relay's stands for every player in another browser. */
    assert(together(guest) == 1 && strstr(packet, "still connecting"));
    assert(together(relay) == 2 && !strcmp(packet, "connectResponse") && clients[1].state == 2);

    /* The host's own player, with a key and without one, and a bot. */
    netadr_t local = guest;
    local.type = NA_LOOPBACK;
    fresh();
    visit(local, 118, COD2X_REVISION, HWID);
    assert(joined == 1);
    fresh();
    visit(local, 118, COD2X_REVISION, "");
    assert(joined == 1);
    local.type = NA_BOT;
    fresh();
    visit(local, 118, 0, "");
    assert(joined == 1);
}

static void banned(void)
{
    /* For a while: also after a visit from another address, which is a cleared site. */
    fresh();
    svs.tempBans[0].guid = SV_Cod2xHwidGuid(HWID);
    svs.tempBans[0].banTime = 500;
    visit(guest, 118, COD2X_REVISION, HWID);
    assert(!joined && strstr(packet, "temporarily banned") && !svs.challenges[5].challenge);
    netadr_t elsewhere = {NA_IP, {9, 9, 9, 9}, 7};
    visit(elsewhere, 118, COD2X_REVISION, HWID);
    assert(!joined && strstr(packet, "temporarily banned") && NET_CompareAdr(recipient, elsewhere));
    visit(elsewhere, 118, COD2X_REVISION, OTHER);
    assert(joined == 1);
    fresh();
    svs.tempBans[0].guid = SV_Cod2xHwidGuid(HWID);
    svs.tempBans[0].banTime = -20000;
    visit(guest, 118, COD2X_REVISION, HWID);
    assert(joined == 1);

    /* For good: ban.txt holds the number made from the identity. */
    fresh();
    snprintf(bans, sizeof(bans), "%i guest\r\n", SV_Cod2xHwidGuid(HWID));
    banFile = 1;
    visit(guest, 118, COD2X_REVISION, HWID);
    assert(!joined && strstr(packet, "permanently banned"));
    visit(guest, 118, COD2X_REVISION, OTHER);
    assert(joined == 1);
}

static void keys(void)
{
    /* The key server's own number never replaces the identity, and its word is kept for scripts. */
    fresh();
    argc = 3;
    argv[0] = "getchallenge";
    argv[1] = "0";
    argv[2] = DIGEST;
    SV_GetChallenge(guest);
    assert(strstr(packet, "getIpAuthorize ") && strstr(packet, " PB \"" DIGEST "\""));
    int slot = 0;
    while (!NET_CompareAdr(svs.challenges[slot].adr, guest)) ++slot;
    char number[16], info[256];
    snprintf(number, sizeof(number), "%d", svs.challenges[slot].challenge);
    argc = 5;
    argv[0] = "ipAuthorize";
    argv[1] = number;
    argv[2] = "accept";
    argv[3] = "KEY_IS_GOOD";
    argv[4] = "123";
    SV_AuthorizeIpPacket(authority);
    assert(!strncmp(packet, "challengeResponse ", 18) && svs.challenges[slot].guid == 0);
    snprintf(info, sizeof(info), "\\protocol\\118\\protocol_cod2x\\6\\cl_hwid2\\" HWID "\\challenge\\%s\\qport\\20", number);
    argc = 2;
    argv[1] = info;
    SV_DirectConnect(guest);
    assert(joined == 1 && !strcmp(SV_Cod2xClientDigest(0), DIGEST));
    assert(!strcmp(SV_Cod2xClientAuthorization(0), "KEY_IS_GOOD"));
    unsigned char ip[4];
    SV_Cod2xClientIp(0, ip);
    assert(ip[0] == 8 && ip[3] == 5);
    assert(!SV_Cod2xClientDigest(1)[0] && !SV_Cod2xClientHwid(1)[0] && !SV_Cod2xClientHwid(-1)[0]);

    /* A denied key, a denial the game doesn't know, and sv_cracked. */
    fresh();
    svs.challenges[5].adr = guest;
    svs.challenges[5].challenge = 19;
    answered("deny", "BAD_CDKEY");
    assert(!strcmp(packet, "needcdkey") && !svs.challenges[5].challenge);
    svs.challenges[5].adr = guest;
    svs.challenges[5].challenge = 19;
    answered("deny", "SOMETHING_ELSE");
    assert(!packet[0] && !svs.challenges[5].challenge);
    svs.challenges[5].adr = guest;
    svs.challenges[5].challenge = 19;
    cracked.current.enabled = 1;
    answered("deny", "BAD_CDKEY");
    assert(!strcmp(packet, "challengeResponse 19"));

    /* A key server that stays silent holds nobody longer than five seconds. */
    fresh();
    argc = 1;
    SV_GetChallenge(guest);
    svs.time += 5000;
    packet[0] = 0;
    SV_GetChallenge(guest);
    assert(strstr(packet, "getIpAuthorize "));
    ++svs.time;
    SV_GetChallenge(guest);
    assert(!strncmp(packet, "challengeResponse ", 18));
}

/* A guest may ask for 40 updates a second, and competitive play does. */
static void updates(void)
{
    static const struct { const char *asked; int wait; } rates[] = {
        {"40", 25}, {"60", 25}, {"30", 33}, {"20", 50}, {"0", 1000}, {"", 50}
    };
    for (unsigned i = 0; i < sizeof(rates) / sizeof(rates[0]); ++i) {
        snprintf(clients[0].userinfo, sizeof(clients[0].userinfo), "\\name\\guest\\rate\\25000\\snaps\\%s", rates[i].asked);
        SV_UserinfoChanged(&clients[0]);
        assert(clients[0].snapshotMsec == rates[i].wait);
    }
}

static void text(void)
{
    char out[64];
    SV_Cod2xStripTextCodes("^1Al^^22ice", out, sizeof(out));
    assert(!strcmp(out, "Alice"));
    SV_Cod2xStripTextCodes("$5 ok $$11x cost $", out, sizeof(out));
    assert(!strcmp(out, " ok x cost $"));
    packets.current.enabled = 0;
    printed[0] = 0;
    SV_Cod2xShowPacket(0, guest, "getstatus\n", 10, 14);
    assert(!printed[0]);
    packets.current.enabled = 1;
    SV_Cod2xShowPacket(0, guest, "getstatus\n", 10, 14);
    assert(strstr(printed, "SV_ConnectionlessPacket: address IP 14") && strstr(printed, "'getstatus\\n'"));
}

int main(void)
{
    fresh();
    SV_Cod2xServerInit();
    assert(SV_Cod2xDiscoveryProtocol() == 120);
    joining();
    banned();
    keys();
    updates();
    text();
    /* Without a CoD2x server running, the host's rules stay out of the way. */
    revision = 0;
    fresh();
    visit(guest, 118, 0, "");
    assert(joined == 1 && clients[0].guid == 123 && SV_Cod2xDiscoveryProtocol() == 118);

    printf("CoD2x host admission in the browser: pass\n");
    return 0;
}
