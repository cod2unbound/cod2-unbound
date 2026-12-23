/* The browser build has 32-bit pointers, so it takes none of the 64-bit branches: what a packet leaves in the channel
 * has to be where the rest of the game reads it, and a long message has to look as a 1.3 server expects it. */
#include <assert.h>
#include <stdlib.h>
#include <string.h>
#define COD2_RECONCILED 1
#define MAX_MSGLEN 0x20000
typedef unsigned char byte;
typedef int Bool, qboolean;
typedef enum { NS_CLIENT1, NS_SERVER } netsrc_t;
typedef struct netadr_t { int type; byte ip[4]; unsigned short port; } netadr_t;
typedef struct netProfileInfo_t { struct { int none; } send, recieve; } netProfileInfo_t;
typedef struct { byte *data; int maxsize, cursize, readcount; } msg_t;
typedef struct { struct { int integer, enabled; } current; } dvar_t;
static const dvar_t off, *showpackets = &off, *showdrop = &off, *packetDebug = &off, *net_showprofile = &off;
static int net_iProfilingOn;
static const char *netsrcString[] = {"client1", "server"};
static byte wire[1500];
static int wireLength;

static void put(msg_t *msg, unsigned value, int bytes)
{
    for (int i = 0; i < bytes; i++) msg->data[msg->cursize++] = (byte)(value >> 8 * i);
}
static unsigned take(msg_t *msg, int bytes)
{
    unsigned value = 0;
    for (int i = 0; i < bytes; i++) value |= (unsigned)msg->data[msg->readcount++] << 8 * i;
    return value;
}
#define MSG_Init(msg, bytes, size) (*(msg) = (msg_t){.data = (bytes), .maxsize = (size)})
#define MSG_WriteLong(msg, value) put(msg, (unsigned)(value), 4)
#define MSG_WriteShort(msg, value) put(msg, (unsigned)(value), 2)
#define MSG_WriteData(msg, bytes, size) (memcpy((msg)->data + (msg)->cursize, bytes, size), (msg)->cursize += (size))
#define MSG_BeginReading(msg) ((msg)->readcount = 0)
#define MSG_ReadLong(msg) ((int)take(msg, 4))
#define MSG_ReadShort(msg) ((short)take(msg, 2))
#define Com_Memcpy memcpy
#define Com_Printf(...) ((void)0)
#define Com_Error(...) abort()
#define NET_AdrToString(address) ""
#define NetProf_PrepProfiling(profile) ((void)(profile))
#define NetProf_AddPacket_core(...) ((void)0)
static int NET_SendPacket(netsrc_t sock, int length, const void *data, netadr_t to)
{
    (void)sock, (void)to;
    assert(length <= (int)sizeof wire);
    memcpy(wire, data, wireLength = length);
    return 1;
}
#include "netchan_source.h"

static byte packet[MAX_MSGLEN + 8], message[MAX_MSGLEN];

static int arrives(netchan_t *to)
{
    msg_t msg = {.data = packet, .maxsize = MAX_MSGLEN + 8, .cursize = wireLength};
    memcpy(packet, wire, wireLength);
    return Netchan_Process(to, &msg) ? msg.cursize : 0;
}

int main(void)
{
    netchan_t *client = calloc(1, sizeof *client), *server = calloc(1, sizeof *server);
    client->outgoingSequence = server->outgoingSequence = 1;
    client->qport = 0x2345;
    server->sock = NS_SERVER;

    for (int i = 0; i < 100; i++) {
        Netchan_Transmit(server, 20, message);
        assert(arrives(client) && client->dropped == 0 && client->incomingSequence == i + 1);
    }
    for (int i = 0; i < 4; i++) Netchan_Transmit(server, 20, message);
    assert(arrives(client) && client->dropped == 3 && client->incomingSequence == 104);
    assert(!arrives(client) && client->incomingSequence == 104); /* the same packet again */

    for (int i = 0; i < MAX_MSGLEN; i++) message[i] = (byte)(i * 7 + (i >> 8));
    static const int lengths[] = {1300, 2600, 0x4001, 70000, MAX_MSGLEN - 4};
    for (unsigned i = 0; i < sizeof lengths / sizeof *lengths; i++) for (int up = 0; up < 2; up++) {
        netchan_t *from = up ? client : server, *to = up ? server : client;
        int length = lengths[i], whole = 0, start = 0;
        Netchan_Transmit(from, length, message);
        for (;; start += 1300) {
            const byte *at = wire + (up ? 6 : 4); /* a client's port comes first */
            assert((at[0] | at[1] << 8 | at[2] << 16 | at[3] << 24) == start);
            if ((whole = arrives(to))) break;
            assert(from->unsentFragments);
            Netchan_TransmitNextFragment(from);
        }
        assert(whole == length + 4 && !memcmp(packet + 4, message, length) && to->dropped == 0);
    }
    free(client), free(server);
    return 0;
}
