/* A page that is closed, crashes or loses its line can't say goodbye any more,
 * and its player would stand on the server until sv_timeout. So the game writes
 * its goodbye ahead of time and leaves it with the relay, which sends it to the
 * server, unchanged, when the player's connection ends without one.
 *
 * It is the packet CL_Disconnect sends, written by the same code. */
#include "common_types.h"
#include "imports.h"
#include "web/goodbye.h"
#include <string.h>

extern void CL_WritePacket(void);
extern void MSG_WriteReliableCommandToBuffer(const char *command, char *buffer, int size);
extern clientConnection_t clientConnections[1];
extern clientActive_t *cl;
extern struct clientStatic_t cls;

/* The server takes only packets with a higher number than the last. This one
 * stays ahead of all the packets of its second. A multiple of 32 keeps the
 * place in outPackets, so that it carries the same moves as the next packet. */
enum { AHEAD = 1 << 20, RENEW = 1000, AGAIN = 100 };

static int making, taken, held;
static int nextTime, lastCommand, lastServerId, lastChallenge;

int Web_MakingGoodbye(void)
{
    return making;
}

void Web_GoodbyeLeft(int sent)
{
    taken = sent;
}

void Web_ForgetGoodbye(void)
{
    if (held)
        Web_LeaveGoodbye("", 1);
    held = 0;
}

void Web_KeepGoodbye(void)
{
    clientConnection_t *conn = &clientConnections[0];
    netchan_t *chan = &conn->netchan;
    char command[sizeof(conn->reliableCommands[0])];
    char *slot;
    outPacket_t *out, packet;
    netProfileInfo_t profile;
    int sequence, lastSent, unsentStart, unsentLength, profiled;

    /* The conditions of CL_Disconnect. A player on this page's own server has no relay. */
    if (conn->state <= CA_CHALLENGING || conn->demoplaying || chan->remoteAddress.type != NA_IP) {
        Web_ForgetGoodbye();
        return;
    }
    if (conn->reliableSequence - conn->reliableAcknowledge > 128)
        return;
    /* The server ignores a command number it has seen and the number of an old map. */
    if (held && cls.realtime - nextTime < 0 && conn->reliableSequence == lastCommand &&
        cl->serverId == lastServerId && conn->challenge == lastChallenge)
        return;

    slot = conn->reliableCommands[(conn->reliableSequence + 1) & 127];
    memcpy(command, slot, sizeof(command));
    sequence = chan->outgoingSequence;
    out = &cl->outPackets[sequence & 31];
    packet = *out;
    lastSent = conn->lastPacketSentTime;
    unsentStart = chan->unsentFragmentStart;
    unsentLength = chan->unsentLength;
    profiled = chan->pProf != NULL;
    if (profiled)
        profile = *chan->pProf;

    lastCommand = conn->reliableSequence++;
    lastServerId = cl->serverId;
    lastChallenge = conn->challenge;
    MSG_WriteReliableCommandToBuffer("disconnect", slot, sizeof(command));
    chan->outgoingSequence = sequence + AHEAD;
    taken = 0;
    making = 1;
    CL_WritePacket();
    making = 0;

    chan->outgoingSequence = sequence;
    conn->reliableSequence = lastCommand;
    memcpy(slot, command, sizeof(command));
    *out = packet;
    conn->lastPacketSentTime = lastSent;
    chan->unsentFragmentStart = unsentStart;
    chan->unsentLength = unsentLength;
    if (profiled && chan->pProf)
        *chan->pProf = profile;

    held = 1;
    nextTime = cls.realtime + (taken ? RENEW : AGAIN);
}
