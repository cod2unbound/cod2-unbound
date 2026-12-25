/* The goodbye that the game leaves with the relay: the engine's own packet code
 * writes it, and the engine's own server code reads it. The packets of a match
 * have to be the same to the last byte with it and without it, over lost
 * packets, a change of the map and packets in pieces.
 *
 * cc -std=gnu11 -w -DCOD2_X64=1 -DWEB_BUILD=1 -DCOD2_FEATURE_NET_HARDENING=1 \
 *   -fno-strict-aliasing -fwrapv -Isrc -Isrc/headers -Isrc/web/seams \
 *   tests/browser/goodbye.c src/web/goodbye.c src/PC/client_mp/cl_input.c \
 *   src/PC/client_mp/cl_net_chan_mp.c src/PC/server_mp/sv_net_chan_mp.c \
 *   src/PC/qcommon/net_chan_mp.c src/PC/qcommon/msg_mp.c src/PC/qcommon/huffman.c \
 *   -Wl,-dead_strip -o goodbye && ./goodbye
 * On Linux: -ffunction-sections -fdata-sections -Wl,--gc-sections. */
#include "common_types.h"
#include "imports.h"
#include "web/goodbye.h"
#include <arpa/inet.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define check(what) do { if (!(what)) { printf("line %d, frame %d: %s\n", __LINE__, frame, #what); exit(1); } } while (0)

static dvar_t off, thirty, one;
const dvar_t *cl_anglespeedkey = &off, *cl_bypassMouseInput = &off, *cl_freelook = &off, *cl_maxpackets = &thirty,
             *cl_mouseAccel = &off, *cl_nodelta = &off, *cl_packetdup = &one, *cl_pitchspeed = &off,
             *cl_sensitivity = &off, *cl_showMouseRate = &off, *cl_showSend = &off, *cl_stanceHoldTime = &off,
             *cl_yawspeed = &off, *com_sv_running = &off, *m_filter = &off, *m_forward = &off, *m_pitch = &off,
             *m_side = &off, *m_yaw = &off, *net_profile = &off, *net_showprofile = &off, *packetDebug = &off,
             *showdrop = &off, *showpackets = &off;
clientConnection_t clientConnections[1];
static clientActive_t player;
clientActive_t *cl = &player;
clientStatic_t cls;
static clientConnection_t *connection = clientConnections;
static LegacyHacks hacks;
LegacyHacks *legacyHacks = &hacks;
void *imp_cl = &cl, *imp_clc = &connection, *imp_legacyHacks = &legacyHacks;
byte *cl_ptr = (byte *)&cl, *clc_ptr = (byte *)&connection;
unsigned int frame_msec = 8;
int com_frameTime;
char loopbacks[1 << 18];

void CL_SyncGpu(void) {}
const signed char ClampChar(const int i) { return i < -128 ? -128 : i > 127 ? 127 : i; }
void Com_Error(int code, const char *format, ...) { (void)code; puts(format); exit(1); }
void Com_Printf(const char *format, ...) { (void)format; }
int Com_sprintf(char *to, int size, const char *format, ...)
{
    va_list list;
    va_start(list, format);
    int length = vsnprintf(to, size, format, list);
    va_end(list);
    return length;
}
void Com_Memcpy(void *to, const void *from, int size) { memcpy(to, from, size); }
void Com_Memset(void *to, int value, int size) { memset(to, value, size); }
int Com_HashKey(char *text, int size)
{
    int hash = 0;
    for (int i = 0; i < size && text[i]; ++i) hash += text[i] * (119 + i);
    return hash ^ (hash >> 10) ^ (hash >> 20);
}
int I_CleanChar(char c) { return c; }
#ifndef FILE_REQUEST /* file_request.c has the engine's own. */
int Host_LastCommandToSend(const clientConnection_t *conn) { return conn->reliableSequence; }
#endif
Bool PM_IsBinocularsADS(const playerState_t *state) { (void)state; return 0; }
void SV_Cod2xShowPacket(void) {}
qboolean Sys_IsLANAddress(netadr_t address) { (void)address; return 0; }
int Sys_Milliseconds(void) { return cls.realtime; }

extern void CL_Input(void);
extern void CL_SendCmd(void);
extern void MSG_WriteReliableCommandToBuffer(const char *command, char *buffer, int size);
extern void MSG_Init(msg_t *msg, byte *data, int size);
extern int MSG_ReadByte(msg_t *msg);
extern int MSG_ReadLong(msg_t *msg);
extern int MSG_ReadBits(msg_t *msg, int bits);
extern char *MSG_ReadString(msg_t *msg);
extern int MSG_ReadBitsCompress(byte *from, byte *to, int size);
extern qboolean Netchan_Process(netchan_t *chan, msg_t *msg);
extern void SV_Netchan_Decode(client_t *client, byte *data, int size);

enum { FRAMES = 9000, PACKETS = 60000 };
static struct { int size; unsigned int sum; byte data[1500]; } sent[2][PACKETS];
static int count[2], run, frame, now;
static struct { int size; byte data[1500]; } kept, pending[64];
static int pendingCount, takenBack, tooLong;
static const int serverPort = 28960;

/* The page's side of the network. */
int Web_LeaveGoodbye(const void *data, int length)
{
    check(run);
    tooLong = 0;
    kept.size = length > 1 ? length : 0;
    takenBack += length == 1;
    memcpy(kept.data, data, length);
    return 1;
}
static int Web_SendDatagram(const void *data, int length, int authorize) { check(0); return 0; }
static int Web_SendPeerDatagram(const void *data, int length, const byte *ip, const unsigned short *port)
{
    check(count[run] < PACKETS && length <= 1500 && ip[0] == 198 && *port == serverPort);
    sent[run][count[run]].size = length;
    memcpy(sent[run][count[run]++].data, data, length);
    check(pendingCount < 64);
    pending[pendingCount].size = length;
    memcpy(pending[pendingCount++].data, data, length);
    return 1;
}
Bool Sys_SendPacket(int length, const void *data, netadr_t to)
{
    if (Web_MakingGoodbye() && *(const int *)data < 0) tooLong = 1;
#include "win_net/04.inc"
}

/* The server's side, as SV_PacketEvent and SV_ExecuteClientMessage go about it. */
static client_t server;
static int serverId;
static char lastText[1024];
static void (*heard)(const char *command); /* For file_request.c. */
static int reads(client_t *client, const byte *data, int size)
{
    static byte buffer[65536], plain[1 << 18];
    msg_t msg, body;
    MSG_Init(&msg, buffer, sizeof(buffer));
    memcpy(buffer, data, size);
    msg.cursize = size;
    if (!Netchan_Process(&client->netchan, &msg)) return 0;
    client->serverId = MSG_ReadByte(&msg);
    client->messageAcknowledge = MSG_ReadLong(&msg);
    check(client->messageAcknowledge >= 0);
    client->reliableAcknowledge = MSG_ReadLong(&msg);
    check(client->reliableAcknowledge <= client->reliableSequence);
    check(client->reliableAcknowledge >= client->reliableSequence - 127);
    SV_Netchan_Decode(client, msg.data + msg.readcount, msg.cursize - msg.readcount);
    MSG_Init(&body, plain, sizeof(plain));
    body.cursize = MSG_ReadBitsCompress(msg.data + msg.readcount, plain, msg.cursize - msg.readcount);
    if (client->serverId != (serverId & 255)) return 0;
    while (MSG_ReadBits(&body, 3) == 2) {
        int number = MSG_ReadLong(&body);
        const char *text = MSG_ReadString(&body);
        if (number <= client->lastClientCommand) continue;
        check(number == client->lastClientCommand + 1);
        client->lastClientCommand = number;
        snprintf(lastText, sizeof(lastText), "%s", text);
        if (heard) heard(text);
    }
    return 1;
}

static unsigned int state;
static int chance(int of) { state = state * 1103515245 + 12345; return (state >> 16) % of; }

static void command(const char *text)
{
    clientConnection_t *conn = connection;
    if (conn->reliableSequence - conn->reliableAcknowledge >= 128) return;
    ++conn->reliableSequence;
    MSG_WriteReliableCommandToBuffer(text, conn->reliableCommands[conn->reliableSequence & 127], 1024);
}

static void play(void)
{
    static clientConnection_t connWas;
    static clientActive_t playerWas;
    static client_t copy;
    char text[1024];
    int goodbyes = 0;

    memset(connection, 0, sizeof(*connection));
    memset(&player, 0, sizeof(player));
    memset(&cls, 0, sizeof(cls));
    memset(&server, 0, sizeof(server));
    state = 20061224;
    cls.realtime = 5000;
    serverId = 16;
    connection->state = CA_ACTIVE;
    connection->challenge = server.challenge = 0x1234567;
    connection->netchan.qport = 4711;
    connection->netchan.outgoingSequence = 1;
    connection->netchan.remoteAddress = (netadr_t){.type = NA_IP, .ip = {198, 51, 100, 7}, .port = serverPort};
    connection->serverAddress = connection->netchan.remoteAddress;
    server.netchan.sock = NS_SERVER;
    player.serverId = serverId;
    player.snap.valid = 1;

    for (frame = 0; frame < FRAMES; ++frame) {
        int step = 4 + chance(14);
        cls.realtime += step;
        com_frameTime = cls.realtime;
        player.serverTime += step;
        player.viewangles[1] = chance(360);
        /* 5 percent lost, and three times nothing for two seconds. */
        int silent = frame % 3000 > 1500 && frame % 3000 < 1700;
        if (!chance(40)) {
            snprintf(text, sizeof(text), "say %d", frame);
            command(text);
        }
        /* Commands that need a packet in pieces, and as many as can wait. */
        if (frame == 700 || frame == 701) {
            memset(text, 'a' + frame % 7, 900);
            text[900] = 0;
            command(text);
        }
        if (frame > 1500 && frame < 1700) command("mr 1 2 3");
        if (frame == 4000) serverId += 16;   /* another map */
        if (frame == 4003) connection->state = CA_PRIMED, player.serverId = serverId;
        if (frame == 4100) connection->state = CA_ACTIVE;
        if (frame % 900 == 899) player.serverId = ++serverId;   /* the round starts again */

        pendingCount = 0;
        CL_SendCmd();
        CL_Input();

        if (run) {
            connWas = *connection;
            playerWas = player;
            Web_KeepGoodbye();
            /* The buffer for packets in pieces holds nothing between two packets. */
            memcpy(connWas.netchan.unsentBuffer, connection->netchan.unsentBuffer, sizeof(connWas.netchan.unsentBuffer));
            check(!memcmp(&connWas, connection, sizeof(connWas)));
            check(!memcmp(&playerWas, &player, sizeof(player)));
        }

        for (int i = 0; i < pendingCount; ++i)
            if (!silent && chance(20)) reads(&server, pending[i].data, pending[i].size);
        if (!silent && chance(20)) {
            /* A snapshot, now and then with a command. */
            connection->reliableAcknowledge = server.lastClientCommand;
            connection->serverMessageSequence = ++server.netchan.outgoingSequence;
            if (!chance(9)) {
                ++server.reliableSequence;
                snprintf(text, sizeof(text), "d %d %d", frame, chance(1000));
                strcpy(server.reliableCommandInfo[server.reliableSequence & 127].cmd, text);
                strcpy(connection->serverCommands[server.reliableSequence & 127], text);
                connection->serverCommandSequence = server.reliableSequence;
            }
            player.snap.valid = 1;
            player.snap.messageNum = connection->serverMessageSequence;
        }

        /* The connection ends here: does the server let the player go? */
        if (run && !tooLong && kept.size && player.serverId == serverId &&
            connection->reliableSequence - connection->reliableAcknowledge < 128) {
            copy = server;
            check(kept.size <= 2048);
            check(reads(&copy, kept.data, kept.size));
            check(!strcmp(lastText, "disconnect") && copy.lastClientCommand == connection->reliableSequence + 1);
            check(!reads(&copy, kept.data, kept.size));   /* The second of the three. */
            ++goodbyes;
        }
    }
    if (!run) return;
    printf("%d packets, %d goodbyes read by the server\n", count[run], goodbyes);
    check(goodbyes > FRAMES * 9 / 10);

    /* Said by the game itself, a demo, a server in this page. */
    check(!takenBack);
    Web_ForgetGoodbye();
    Web_ForgetGoodbye();
    check(takenBack == 1 && !kept.size);
    Web_KeepGoodbye();
    check(kept.size);
    connection->demoplaying = 1;
    Web_KeepGoodbye();
    check(takenBack == 2 && !kept.size);
    connection->demoplaying = 0;
    connection->netchan.remoteAddress.type = NA_LOOPBACK;
    Web_KeepGoodbye();
    check(takenBack == 2 && !kept.size);
}

int main(void)
{
    thirty.current.integer = 30;
    one.current.integer = 1;
    play();
    run = 1;
    play();
    check(count[0] > 2000 && count[0] == count[1]);
    for (int i = 0; i < count[0]; ++i)
        check(sent[0][i].size == sent[1][i].size && !memcmp(sent[0][i].data, sent[1][i].data, sent[0][i].size));
    puts("PASS");
    return 0;
}
