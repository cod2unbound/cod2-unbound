/* SV_PacketEvent (src/PC/server_mp/sv_main_mp.c), compiled from the whole
 * production file: a client packet whose reliable-command acknowledgement lies
 * outside the window the server holds (sequence - 127 to sequence) is dropped
 * and the acknowledgement reset, as the original already did for one end. The
 * original took a number ahead of the sequence, such as 0x7fffffff, and the
 * next update to that client looped about two billion times. The packets a
 * real client sends are handled as before.
 * The same file, more checks:
 *  - A router's new port in the middle of a match is taken from a new packet of
 *    the connection, not from an old or impossible one, nor from a voice packet.
 *  - A client in the game cannot acknowledge a message that was not sent. One
 *    that repeats an old acknowledgement after a loss is heard, and so is a
 *    connecting one that still names a message of its last connection.
 *  - A query with a challenge over 128 characters is not answered.
 * Engine services the file calls
 * are small stand-ins; any other one aborts. */
#include "common_types.h"
#include "imports.h"
#include <stdio.h>
#include <stdlib.h>

extern void SV_PacketEvent(netadr_t from, msg_t *msg);

static int failures;

#define CHECK(expr)                                                        \
    do {                                                                   \
        if (!(expr)) {                                                     \
            fprintf(stderr, "%s:%d: failed: %s\n", __FILE__, __LINE__, #expr); \
            ++failures;                                                    \
        }                                                                  \
    } while (0)

serverStatic_t svs;
void *imp_svs = &svs;
static void *bgsValue;
void *imp_bgs = &bgsValue;
static dvar_t maxClientsDvar;
const dvar_t *sv_maxclients = &maxClientsDvar;

static int longs[4], longRead;
static int executed;
static int processed = 1, messageAcknowledge = 100, clientState = 4, fromPort = 5000;
static int voices, replies;
static char challenge[1000] = "xxx";

void Com_Printf(const char *fmt, ...) { (void)fmt; }
void Com_DPrintf(const char *fmt, ...) { (void)fmt; }
void SV_ResetSkeletonCache(void) {}
void MSG_BeginReading(msg_t *msg) { msg->readcount = 0; }
int MSG_ReadLong(msg_t *msg)
{
    (void)msg;
    return longs[longRead++];
}
int MSG_ReadShort(msg_t *msg)
{
    (void)msg;
    return 7;
}
int MSG_ReadByte(msg_t *msg)
{
    (void)msg;
    return 0x21;
}
qboolean NET_CompareBaseAdr(netadr_t a, netadr_t b)
{
    return a.type == b.type && !memcmp(a.ip, b.ip, 4);
}
qboolean Netchan_Process(netchan_t *chan, msg_t *msg)
{
    (void)chan;
    (void)msg;
    return processed;
}
void SV_Netchan_Decode(client_t *client, byte *data, int remaining)
{
    (void)client;
    (void)data;
    (void)remaining;
}
void SV_ExecuteClientMessage(client_t *cl, msg_t *msg)
{
    (void)cl;
    (void)msg;
    ++executed;
}

static client_t *packet(int sequence, int acknowledge)
{
    client_t *cl = &svs.clients[1];
    netadr_t from;
    msg_t msg;
    byte data[32];

    memset(&from, 0, sizeof(from));
    from.type = NA_IP;
    from.ip[0] = 203;
    from.ip[3] = 9;
    from.port = 5000;
    memset(cl, 0, sizeof(*cl));
    cl->state = clientState;
    cl->netchan.remoteAddress = from;
    cl->netchan.outgoingSequence = 101;
    from.port = fromPort;
    cl->netchan.qport = 7;
    cl->reliableSequence = sequence;
    cl->reliableSent = sequence;

    memset(&msg, 0, sizeof(msg));
    memset(data, 0, sizeof(data));
    msg.data = data;
    msg.cursize = sizeof(data);
    msg.maxsize = sizeof(data);
    longs[0] = 1;           /* netchan sequence, read again by the stand-in */
    longs[1] = messageAcknowledge; /* messageAcknowledge */
    longs[2] = acknowledge; /* reliableAcknowledge */
    longRead = 0;
    executed = 0;
    SV_PacketEvent(from, &msg);
    return cl;
}

void SV_PreGameUserVoice(client_t *cl, msg_t *msg) { (void)cl; (void)msg; ++voices; }
void SV_UserVoice(client_t *cl, msg_t *msg) { (void)cl; (void)msg; ++voices; }
extern void SV_VoicePacket(netadr_t from, msg_t *msg);
extern void SVC_Info(netadr_t from);
extern void SVC_Status(netadr_t from);

static dvar_t zeroDvar, textDvar;
const dvar_t *sv_privateClients = &zeroDvar, *sv_hostname = &textDvar, *sv_mapname = &textDvar, *sv_gametype = &textDvar;
const dvar_t *sv_pure = &zeroDvar, *sv_minPing = &zeroDvar, *sv_maxPing = &zeroDvar, *sv_allowAnonymous = &zeroDvar;
const dvar_t *sv_disableClientConsole = &zeroDvar, *com_dedicated = &zeroDvar, *sv_voice = &zeroDvar, *sv_punkbuster = &zeroDvar;
static int serverIwds;
void *imp_fs_numServerIwds = &serverIwds;
char *SV_Cmd_Argv(int i) { return i == 1 ? challenge : (char *)""; }
void Info_SetValueForKey(char *s, const char *key, const char *value) { (void)s; (void)key; (void)value; }
char *Info_ValueForKey(const char *s, const char *key) { (void)s; (void)key; return (char *)""; }
char *Dvar_InfoString(int bit) { (void)bit; return (char *)""; }
const char *Dvar_GetString(const char *name) { (void)name; return ""; }
int Dvar_GetInt(const char *name) { (void)name; return 0; }
Bool Dvar_GetBool(const char *name) { (void)name; return 0; }
char *va(const char *format, ...) { (void)format; return (char *)""; }
void I_strncpyz(char *out, const char *s, int size) { snprintf(out, (size_t)size, "%s", s); }
void I_strncat(char *out, int size, const char *s) { (void)out; (void)size; (void)s; }
int Com_sprintf(char *out, int size, const char *format, ...) { (void)format; if (size) out[0] = 0; return 0; }
Bool NET_OutOfBandPrint(netsrc_t sock, netadr_t to, const char *text) { (void)sock; (void)to; (void)text; ++replies; return 1; }
static byte largeBuffer[0x20000];
void LargeLocal_LargeLocal(void *local, int size) { (void)local; (void)size; }
void *LargeLocal_GetBuf(void *local) { (void)local; return largeBuffer; }
void ZN10LargeLocalD1Ev(void *local) { (void)local; }
int Cod2x_ServerGameVersion(void) { return 6; }
int SV_Cod2xDiscoveryProtocol(void) { return 118; }

static int queries(int length)
{
    netadr_t from = { .type = NA_IP, .ip = { 203, 0, 0, 9 } };
    memset(challenge, 'x', (size_t)length);
    challenge[length] = '\0';
    replies = 0;
    svs.time += 5000;
    SVC_Info(from);
    SVC_Status(from);
    return replies;
}

static void test_port(void)
{
    client_t *cl;
    msg_t msg;
    byte data[32] = { 0 };
    netadr_t from;

    fromPort = 6000;
    cl = packet(300, 300);
    CHECK(executed == 1 && cl->netchan.remoteAddress.port == 6000 && "a router's new port is followed");
    processed = 0; /* an old number, a repeat or part of a message */
    cl = packet(300, 300);
    CHECK(executed == 0 && cl->netchan.remoteAddress.port == 5000);
    processed = 1;
    cl = packet(300, 301);
    CHECK(executed == 0 && cl->netchan.remoteAddress.port == 5000);

    memset(&msg, 0, sizeof(msg));
    msg.data = data;
    msg.cursize = msg.maxsize = sizeof(data);
    from = cl->netchan.remoteAddress;
    from.port = 6000;
    voices = 0;
    SV_VoicePacket(from, &msg);
    CHECK(voices == 1 && cl->netchan.remoteAddress.port == 5000);
    fromPort = 5000;
}

static void test_message_acknowledgement(void)
{
    messageAcknowledge = 101;
    packet(300, 300);
    CHECK(executed == 0 && "the next message to be sent cannot be acknowledged");
    messageAcknowledge = 0x7fffffff;
    fromPort = 6000;
    CHECK(packet(300, 300)->netchan.remoteAddress.port == 5000 && executed == 0);
    CHECK(svs.clients[1].state == 4 && "ignored, not dropped");
    fromPort = 5000;
    messageAcknowledge = 100;
    packet(300, 300);
    CHECK(executed == 1);
    messageAcknowledge = 40; /* the same one again, long after a loss */
    packet(300, 300);
    packet(300, 300);
    CHECK(executed == 1);
    for (clientState = 2; clientState < 4; ++clientState) {
        messageAcknowledge = 5000;
        packet(300, 300);
        CHECK(executed == 1 && "a connecting client still names its last connection's message");
    }
    clientState = 4;
    messageAcknowledge = 100;
}

int main(void)
{
    client_t *cl;

    svs.clients = calloc(4, sizeof(client_t));
    maxClientsDvar.current.integer = 4;

    /* A real client acknowledges what it has received. */
    cl = packet(300, 300);
    CHECK(executed == 1 && cl->reliableAcknowledge == 300);
    cl = packet(300, 173);
    CHECK(executed == 1 && cl->reliableAcknowledge == 173);
    cl = packet(0, 0);
    CHECK(executed == 1);

    /* Too old: dropped, as the original did. */
    cl = packet(300, 172);
    CHECK(executed == 0 && cl->reliableAcknowledge == 300);

    /* Ahead of the server, or far off: dropped now. */
    cl = packet(300, 0x7fffffff);
    CHECK(executed == 0 && cl->reliableAcknowledge == 300);
    cl = packet(300, 301);
    CHECK(executed == 0 && cl->reliableAcknowledge == 300);
    cl = packet(5, (int)0x80000000u);
    CHECK(executed == 0 && cl->reliableAcknowledge == 5);

    test_port();
    test_message_acknowledgement();
    textDvar.current.string = "";
    memset(&svs.clients[1], 0, sizeof(client_t));
    CHECK(queries(3) == 2 && queries(128) == 2);
    CHECK(queries(129) == 0 && queries(900) == 0);

    if (failures) {
        fprintf(stderr, "%d checks failed\n", failures);
        return 1;
    }
    return 0;
}
