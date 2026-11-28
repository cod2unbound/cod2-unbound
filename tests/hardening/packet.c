/* SV_PacketEvent (src/PC/server_mp/sv_main_mp.c), compiled from the whole
 * production file: a client packet whose reliable-command acknowledgement lies
 * outside the window the server holds (sequence - 127 to sequence) is dropped
 * and the acknowledgement reset, as the original already did for one end. The
 * original took a number ahead of the sequence, such as 0x7fffffff, and the
 * next update to that client looped about two billion times. The packets a
 * real client sends are handled as before. Engine services the file calls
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
    return 1;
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
    cl->state = 4;
    cl->netchan.remoteAddress = from;
    cl->netchan.qport = 7;
    cl->reliableSequence = sequence;
    cl->reliableSent = sequence;

    memset(&msg, 0, sizeof(msg));
    memset(data, 0, sizeof(data));
    msg.data = data;
    msg.cursize = sizeof(data);
    msg.maxsize = sizeof(data);
    longs[0] = 1;           /* netchan sequence, read again by the stand-in */
    longs[1] = 100;         /* messageAcknowledge */
    longs[2] = acknowledge; /* reliableAcknowledge */
    longRead = 0;
    executed = 0;
    SV_PacketEvent(from, &msg);
    return cl;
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

    if (failures) {
        fprintf(stderr, "%d checks failed\n", failures);
        return 1;
    }
    return 0;
}
