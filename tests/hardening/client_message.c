/* SV_ExecuteClientMessage (src/PC/server_mp/sv_client_mp.c), compiled from the
 * whole production file. Two checks:
 *  - Flood window (issue 216): a settings update ("userinfo") always ran, but
 *    it also opened the 800 ms window, so a chat line sent just after it was
 *    dropped. Now the update leaves the window alone. Two chat lines 800 ms
 *    apart, and a chat line right after another, behave as before.
 *  - Wrong server id: an active client is no longer sent the gamestate again
 *    (which put it back through the primed state); a connecting client whose
 *    gamestate was lost still gets it.
 *  - Round restart during a download: a client whose id is one round behind has
 *    its "donedl" read and gets the gamestate. It is not put into the world
 *    meanwhile, gets a lost gamestate again, and once it uses the new id a
 *    further restart treats it as any loading client. A client that downloaded
 *    nothing, and an active one, are treated as before.
 *  - Commands in one message: a client keeps at most 128 until they are
 *    acknowledged, so the 129th in one message is left alone.
 *  - A download block is acknowledged once the server has read it.
 * Engine services the file calls are small stand-ins; any other one aborts. */
#include "common_types.h"
#include "imports.h"
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>

extern void SV_ExecuteClientMessage(client_t *cl, msg_t *msg);

static int failures;

#define CHECK(expr)                                                        \
    do {                                                                   \
        if (!(expr)) {                                                     \
            fprintf(stderr, "%s:%d: failed: %s\n", __FILE__, __LINE__, #expr); \
            ++failures;                                                    \
        }                                                                  \
    } while (0)

serverStatic_t svs;
server_t sv;
void *imp_svs = &svs;
static int serverId = 0x25;
void *imp_sv_serverId_value = &serverId;
static dvar_t showCommandsDvar, floodProtectDvar, pureDvar, dedicatedDvar, lanAuthorizeDvar;
static const dvar_t *showCommandsPtr = &showCommandsDvar, *floodProtectPtr = &floodProtectDvar,
                    *purePtr = &pureDvar, *dedicatedPtr = &dedicatedDvar, *lanAuthorizePtr = &lanAuthorizeDvar;
void *imp_sv_showCommands = &showCommandsPtr;
void *imp_sv_floodProtect = &floodProtectPtr;
void *imp_sv_pure = &purePtr;
void *imp_com_dedicated = &dedicatedPtr;
void *imp_net_lanauthorize = &lanAuthorizePtr;
static LegacyHacks hacks;
static LegacyHacks *hacksPtr = &hacks;
void *imp_legacyHacks = &hacksPtr;

/* What the server did. */
static char gameCommands[8][64];
static int gameCommandCount;
static int userinfoChanges;
static int gamestatesSent;

/* The packet: command kinds, numbers and packetStrings, read in order. */
static int bits[1001], bitCount, bitRead;
static int longs[1001], longCount, longRead;
static const char *packetStrings[1001];
static int packetStringCount, packetStringRead;

static char argv[8][1024];
static int argc;

void Com_Printf(const char *fmt, ...) { (void)fmt; }
void Com_DPrintf(const char *fmt, ...) { (void)fmt; }
int Com_sprintf(char *dest, int size, const char *fmt, ...)
{
    va_list ap;
    int n;
    va_start(ap, fmt);
    n = vsnprintf(dest, (size_t)size, fmt, ap);
    va_end(ap);
    return n;
}
void I_strncpyz(char *dest, const char *src, int destsize) { snprintf(dest, (size_t)destsize, "%s", src); }
int I_strncmp(const char *a, const char *b, int n) { return strncmp(a, b, (size_t)n); }
char *Info_ValueForKey(const char *s, const char *key)
{
    (void)s;
    (void)key;
    return (char *)"";
}
qboolean Sys_IsLANAddress(netadr_t adr)
{
    (void)adr;
    return 0;
}
void MSG_Init(msg_t *buf, byte *data, int length)
{
    memset(buf, 0, sizeof(*buf));
    buf->data = data;
    buf->maxsize = length;
}
int MSG_ReadBitsCompress(byte *from, byte *to, int size)
{
    (void)from;
    (void)to;
    return size;
}
int MSG_ReadBits(msg_t *msg, int n)
{
    (void)msg;
    CHECK(n == 3);
    return bitRead < bitCount ? bits[bitRead++] : 3;
}
int MSG_ReadLong(msg_t *msg)
{
    (void)msg;
    return longRead < longCount ? longs[longRead++] : 0;
}
char *MSG_ReadString(msg_t *msg)
{
    (void)msg;
    return (char *)(packetStringRead < packetStringCount ? packetStrings[packetStringRead++] : "");
}
void SV_Cmd_TokenizeString(const char *text)
{
    const char *p = text;

    argc = 0;
    while (*p && argc < 8) {
        int n = 0;
        while (*p == ' ')
            ++p;
        if (!*p)
            break;
        if (*p == '"') {
            ++p;
            while (*p && *p != '"' && n < 1023)
                argv[argc][n++] = *p++;
            if (*p == '"')
                ++p;
        } else {
            while (*p && *p != ' ' && n < 1023)
                argv[argc][n++] = *p++;
        }
        argv[argc++][n] = '\0';
    }
}
char *SV_Cmd_Argv(int i)
{
    return i < argc ? argv[i] : (char *)"";
}
int SV_Cmd_Argc(void) { return argc; }
qboolean SV_Loaded(void) { return 1; }
void ClientCommand(int clientNum)
{
    (void)clientNum;
    if (gameCommandCount < 8)
        snprintf(gameCommands[gameCommandCount++], 64, "%s", SV_Cmd_Argv(0));
}
void ClientUserinfoChanged(int clientNum)
{
    (void)clientNum;
    ++userinfoChanges;
}
void SV_UpdateServerCommandsToClient(client_t *client, msg_t *msg)
{
    (void)client;
    (void)msg;
}
void SV_SendMessageToClient(msg_t *msg, client_t *client)
{
    (void)msg;
    (void)client;
    ++gamestatesSent;
}
void MSG_WriteByte(msg_t *msg, int c) { (void)msg; (void)c; }
void MSG_WriteShort(msg_t *msg, int c) { (void)msg; (void)c; }
void MSG_WriteLong(msg_t *msg, int c) { (void)msg; (void)c; }
void MSG_WriteBigString(msg_t *msg, const char *s) { (void)msg; (void)s; }
void MSG_WriteDeltaEntity(msg_t *msg, void *from, void *to, int force)
{
    (void)msg;
    (void)from;
    (void)to;
    (void)force;
}
static byte largeBuffer[0x20000];
void LargeLocal_LargeLocal(void *ll, int size)
{
    (void)ll;
    CHECK(size <= (int)sizeof(largeBuffer));
}
void *LargeLocal_GetBuf(void *ll)
{
    (void)ll;
    return largeBuffer;
}
void ZN10LargeLocalD1Ev(void *ll) { (void)ll; }

static client_t *client(void)
{
    return &svs.clients[2];
}

static void send_commands(int time, const char *const *commands, int count)
{
    int i;

    svs.time = time;
    bitCount = bitRead = longCount = longRead = packetStringCount = packetStringRead = 0;
    for (i = 0; i < count; ++i) {
        bits[bitCount++] = 2;
        longs[longCount++] = client()->lastClientCommand + 1 + i;
        packetStrings[packetStringCount++] = commands[i];
    }
    bits[bitCount++] = 3;
    {
        msg_t msg;
        byte data[8] = { 0 };
        memset(&msg, 0, sizeof(msg));
        msg.data = data;
        msg.cursize = sizeof(data);
        SV_ExecuteClientMessage(client(), &msg);
    }
}

static void send_command(int time, const char *command)
{
    send_commands(time, &command, 1);
}

/* Entering the world after a round restart. */
static int entered;
static gentity_t worldEntity;
gentity_t *SV_GentityNum(int num) { (void)num; return &worldEntity; }
void ClientBegin(int clientNum) { (void)clientNum; ++entered; }
int Cod2x_ServerGameVersion(void) { return 6; }
void SV_SendServerCommand(client_t *cl, svscmd_type type, const char *fmt, ...) { (void)cl; (void)type; (void)fmt; }

static void reset_client(int state)
{
    memset(client(), 0, sizeof(*client()));
    client()->state = state;
    client()->serverId = serverId;
    gameCommandCount = userinfoChanges = gamestatesSent = 0;
}

static void test_flood_window(void)
{
    floodProtectDvar.current.enabled = 1;

    /* Settings update, then chat 300 ms later: both reach the game. */
    reset_client(4);
    send_command(10000, "userinfo \"\\name\\New name\\rate\\25000\"");
    send_command(10300, "say hello");
    CHECK(userinfoChanges == 1);
    CHECK(gameCommandCount == 1 && !strcmp(gameCommands[0], "say"));

    /* Both in one packet. */
    reset_client(4);
    {
        static const char *const both[] = { "userinfo \"\\name\\Other\"", "say hi" };
        send_commands(20000, both, 2);
    }
    CHECK(userinfoChanges == 1 && gameCommandCount == 1);

    /* Unchanged: a chat line inside the window is dropped (and moves the
       window on), one after it reaches the game, and an update sent inside
       the window is still applied. */
    reset_client(4);
    send_command(30000, "say one");
    send_command(30200, "say two");
    send_command(31100, "say three");
    CHECK(gameCommandCount == 2 && !strcmp(gameCommands[1], "say"));
    send_command(31200, "userinfo \"\\name\\Late\"");
    CHECK(userinfoChanges == 1 && gameCommandCount == 2);

    /* A connecting client is not limited, as before. */
    reset_client(3);
    send_command(40000, "say one");
    send_command(40100, "say two");
    CHECK(gameCommandCount == 2);
}

static void test_wrong_server_id(void)
{
    /* Active client, other map's id, gamestate acknowledged long ago. */
    reset_client(4);
    client()->serverId = 0x15;
    client()->messageAcknowledge = 500;
    client()->gamestateMessageNum = 10;
    {
        msg_t msg;
        byte data[8] = { 0 };
        memset(&msg, 0, sizeof(msg));
        msg.data = data;
        msg.cursize = sizeof(data);
        bitCount = bitRead = 0;
        SV_ExecuteClientMessage(client(), &msg);
    }
    CHECK(gamestatesSent == 0);
    CHECK(client()->state == 4);

    /* A connecting client that lost its gamestate still gets it again. */
    reset_client(2);
    client()->serverId = 0x15;
    client()->messageAcknowledge = 500;
    client()->gamestateMessageNum = 10;
    {
        msg_t msg;
        byte data[8] = { 0 };
        memset(&msg, 0, sizeof(msg));
        msg.data = data;
        msg.cursize = sizeof(data);
        bitCount = bitRead = 0;
        SV_ExecuteClientMessage(client(), &msg);
    }
    CHECK(gamestatesSent == 1);
}

static void test_restart_during_download(void)
{
    const int first = serverId;

    /* The round restarts during the transfer, or after its last block. */
    reset_client(3);
    entered = 0;
    send_command(50000, "download mod/mod.iwd");
    CHECK(!strcmp(client()->downloadName, "mod/mod.iwd"));
    ++serverId;
    client()->downloadCurrentBlock = 1;
    send_command(50050, "nextdl 0"); /* the last block: its size here is 0 */
    CHECK(!client()->downloadName[0]);
    send_commands(50100, NULL, 0); /* the message that used to enter the world */
    CHECK(client()->state == 3 && !entered && !gamestatesSent);
    client()->messageAcknowledge = 20;
    client()->netchan.outgoingSequence = 25;
    send_command(50150, "donedl");
    CHECK(gamestatesSent == 1 && client()->state == 3);

    /* On its way: the old id for a moment longer. */
    send_commands(50200, NULL, 0);
    CHECK(client()->state == 3 && !entered && gamestatesSent == 1);
    /* Lost: a later message was received, the id is still the old one. */
    client()->messageAcknowledge = 26;
    client()->netchan.outgoingSequence = 27;
    send_commands(50250, NULL, 0);
    CHECK(gamestatesSent == 2 && !entered);

    /* Arrived. Another restart while it loads the map: as any loading client. */
    client()->serverId = serverId;
    client()->messageAcknowledge = 28;
    send_commands(50300, NULL, 0);
    ++serverId;
    send_commands(50350, NULL, 0);
    CHECK(client()->state == 4 && entered == 1 && gamestatesSent == 2);

    /* In the match: a restart sends no gamestate and reads no command. */
    ++serverId;
    send_command(50400, "say hello");
    CHECK(client()->state == 4 && entered == 1 && gamestatesSent == 2 && !gameCommandCount);

    /* A client that downloaded nothing. */
    reset_client(3);
    entered = 0;
    ++serverId;
    send_commands(51000, NULL, 0);
    CHECK(client()->state == 4 && entered == 1 && !gamestatesSent);
    serverId = first;

    /* A download that ended without a restart leaves nothing behind. */
    reset_client(3);
    entered = 0;
    send_command(52000, "download mod/mod.iwd");
    client()->downloadCurrentBlock = 1;
    send_command(52050, "nextdl 0");
    send_command(52100, "donedl");
    CHECK(gamestatesSent == 1);
    ++serverId;
    send_commands(52150, NULL, 0);
    CHECK(client()->state == 4 && entered == 1 && gamestatesSent == 1);
    serverId = first;
}

static void test_command_count(void)
{
    static const char *many[1000];
    int i;

    for (i = 0; i < 1000; ++i)
        many[i] = "userinfo \"\\name\\Many\"";
    floodProtectDvar.current.enabled = 1;

    /* All a real client can hold, after a long loss: every one runs. */
    reset_client(4);
    send_commands(60000, many, 128);
    CHECK(userinfoChanges == 128 && client()->lastClientCommand == 128 && client()->state == 4);

    /* Sent again because the acknowledgement was lost: none runs twice, no one is dropped. */
    client()->lastClientCommand = 0;
    userinfoChanges = 0;
    send_commands(60050, many, 100);
    client()->lastClientCommand = 0;
    send_commands(60100, many, 0);
    client()->lastClientCommand = 100;
    CHECK(userinfoChanges == 100 && client()->state == 4);

    reset_client(4);
    send_commands(60200, many, 1000);
    CHECK(userinfoChanges == 128 && client()->lastClientCommand == 128 && client()->state == 4);
}

static void test_download_acknowledgement(void)
{
    reset_client(3);
    send_command(70000, "download mod/mod.iwd");
    /* Block 0 is not read yet: the download goes on as if nothing came. */
    send_command(70050, "nextdl 0");
    CHECK(!strcmp(client()->downloadName, "mod/mod.iwd") && client()->downloadClientBlock == 0);
    CHECK(client()->state == 3);

    /* Read and sent: the next one is due. Then again one that is not read. */
    client()->downloadCurrentBlock = 1;
    client()->downloadBlockSize[0] = 2048;
    client()->downloadBlockSize[1] = 2048; /* left from an earlier turn of the eight blocks */
    send_command(70100, "nextdl 0");
    CHECK(client()->downloadClientBlock == 1);
    send_command(70150, "nextdl 1");
    CHECK(client()->downloadClientBlock == 1 && client()->downloadName[0]);
}

int main(void)
{
    static char empty[1];
    int i;

    for (i = 0; i < 2048; ++i)
        sv.configstrings[i] = empty;
    svs.clients = calloc(8, sizeof(client_t));
    test_flood_window();
    test_wrong_server_id();
    test_restart_during_download();
    test_command_count();
    test_download_acknowledgement();
    if (failures) {
        fprintf(stderr, "%d checks failed\n", failures);
        return 1;
    }
    return 0;
}
