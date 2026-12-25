/* A server on the local network gets one packet for every frame in the original. In a browser the relay takes 400
 * packets a second from a player (GamePacketBudget in tools/web/game_relay.py), so the browser build sends at most
 * 250. The engine's own code decides here when a packet goes out and which moves it carries.
 *
 * cc -std=gnu11 -w -DCOD2_X64=1 -DWEB_BUILD=1 -D__EMSCRIPTEN__=1 -fno-strict-aliasing -fwrapv \
 *   -Isrc -Isrc/headers -Isrc/web/seams tests/browser/local_packets.c \
 *   src/PC/client_mp/cl_input.c src/PC/qcommon/msg_mp.c src/PC/qcommon/huffman.c \
 *   -Wl,-dead_strip -o local_packets && ./local_packets
 * On Linux: -ffunction-sections -fdata-sections -Wl,--gc-sections. */
#include "common_types.h"
#include "imports.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define check(what) do { if (!(what)) { printf("line %d, %d frames a second: %s\n", __LINE__, perSecond, #what); exit(1); } } while (0)

static dvar_t off, most, copies;
const dvar_t *cl_anglespeedkey = &off, *cl_bypassMouseInput = &off, *cl_freelook = &off, *cl_maxpackets = &most,
             *cl_mouseAccel = &off, *cl_nodelta = &off, *cl_packetdup = &copies, *cl_pitchspeed = &off,
             *cl_sensitivity = &off, *cl_showMouseRate = &off, *cl_showSend = &off, *cl_stanceHoldTime = &off,
             *cl_yawspeed = &off, *m_filter = &off, *m_forward = &off, *m_pitch = &off, *m_side = &off, *m_yaw = &off;
static clientConnection_t held, *connection = &held;
static clientActive_t player, *active = &player;
clientStatic_t cls;
static LegacyHacks hacks;
LegacyHacks *legacyHacks = &hacks;
void *imp_cl = &active, *imp_clc = &connection, *imp_legacyHacks = &legacyHacks;
unsigned int frame_msec = 1;
int com_frameTime;

void CL_SyncGpu(void) {}
const signed char ClampChar(const int i) { return i < -128 ? -128 : i > 127 ? 127 : i; }
void Com_Error(int code, const char *format, ...) { (void)code; puts(format); exit(1); }
static int leftOut;
void Com_Printf(const char *format, ...) { leftOut |= !strncmp(format, "MAX_PACKET_USERCMDS", 19); }
void Com_Memcpy(void *to, const void *from, int size) { memcpy(to, from, size); }
void Com_Memset(void *to, int value, int size) { memset(to, value, size); }
int Com_HashKey(char *text, int size) { (void)text; (void)size; return 0; }
char I_CleanChar(char c) { return c; }
int Host_LastCommandToSend(const clientConnection_t *conn) { return conn->reliableSequence; }
Bool PM_IsBinocularsADS(const playerState_t *state) { (void)state; return 0; }

/* As the engine's (win_net.c), for the addresses used here. */
qboolean Sys_IsLANAddress(netadr_t to) { return to.type == NA_LOOPBACK || to.ip[0] == 192 && to.ip[1] == 168; }

static int perSecond, packets, lastMove, inSecond, worst, shortest, lastTime;
void CL_Netchan_Transmit(netchan_t *chan, byte *data, int length)
{
    outPacket_t *out = &player.outPackets[chan->outgoingSequence & 31];
    ++packets;
    ++inSecond;
    if (inSecond > worst) worst = inSecond;
    if (lastTime && cls.realtime - lastTime < shortest) shortest = cls.realtime - lastTime;
    lastTime = cls.realtime;
    /* It ends with the newest move. */
    check(out->p_cmdNumber == player.cmdNumber && out->p_realtime == cls.realtime);
    lastMove = player.cmdNumber;
    ++chan->outgoingSequence;
}
void CL_Netchan_TransmitNextFragment(netchan_t *chan) { (void)chan; }

extern void CL_Input(void);

/* Ten seconds of a match. Gives the packets of an average second. */
static int play(int frames, netadr_t server)
{
    memset(&held, 0, sizeof(held));
    memset(&player, 0, sizeof(player));
    memset(&cls, 0, sizeof(cls));
    perSecond = frames;
    packets = lastMove = worst = lastTime = leftOut = 0;
    shortest = 1000;
    held.state = CA_ACTIVE;
    held.netchan.outgoingSequence = 1;
    held.netchan.remoteAddress = held.serverAddress = server;
    player.snap.valid = 1;
    for (int frame = 0; frame < frames * 10; ++frame) {
        if (frame % frames == 0) inSecond = 0;
        cls.realtime = com_frameTime = 5000 + (int)(frame * 1000LL / frames);
        player.serverTime = cls.realtime;
        CL_Input();
    }
    check(player.cmdNumber == frames * 10 && player.cmdNumber - lastMove <= frames / most.current.integer + 1);
    return packets / 10;
}

int main(void)
{
    static const int rates[] = {30, 60, 85, 120, 125, 144, 165, 240, 250, 300, 333, 400, 500, 600, 684, 1000};
    const netadr_t local = {.type = NA_IP, .ip = {192, 168, 1, 7}, .port = 28960}, page = {.type = NA_LOOPBACK},
                   internet = {.type = NA_IP, .ip = {198, 51, 100, 7}, .port = 28960};
    most.current.integer = 30;
    for (copies.current.integer = 0; copies.current.integer <= 5; ++copies.current.integer)
        for (int i = 0; i < (int)(sizeof(rates) / sizeof(*rates)); ++i) {
            int frames = rates[i], sent = play(frames, local);
            if (!copies.current.integer) printf("%4d frames, %3d packets a second, %d ms apart at least\n", frames, sent, shortest);
            /* Up to 250 every frame has its packet, as in the original. */
            check(frames > 250 ? sent <= 250 && worst <= 251 && shortest >= 4 && sent >= 125 : sent == frames);
            check(!leftOut);   /* every move fits into the packets, also with cl_packetdup 5 */
            check(play(frames, page) == frames);
            check(play(frames, internet) <= 31);
        }
    puts("PASS");
    return 0;
}
