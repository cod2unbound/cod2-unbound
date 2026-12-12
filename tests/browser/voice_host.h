/* A listen server and three clients in memory. The stock sender's bytes
 * come from CheckCapture. A CoD2x host receives a synthetic stock frame. */
static byte uplink[4096], downlink[16384], scratch[0x20000];
static int uplinkSize, downlinkSize;
static serverStatic_t svs;
void *imp_svs = &svs;
static client_t peers[64];
static gentity_t entities[64];
static gclient_s players[3];
static level_locals_t gameLevel;
static dvar_t globalVoice, echoVoice, deadVoice, maxClients;
const dvar_t *voice_global = &globalVoice, *voice_localEcho = &echoVoice;
const dvar_t *voice_deadChat = &deadVoice, *sv_maxclients = &maxClients;

extern int MSG_ReadShort(msg_t *);
extern void SV_SendClientVoiceData(client_t *);
extern void SV_PreGameUserVoice(client_t *, msg_t *);
extern void SV_UserVoice(client_t *, msg_t *);
extern Bool SV_ClientWantsVoiceData(int);
extern Bool SV_ClientHasClientMuted(int, int);
extern void SV_QueueVoicePacket(int, int, VoicePacket_t *);

void LargeLocal_LargeLocal(const LargeLocal *local, int size)
{
    (void)local;
    assert(size == sizeof scratch);
}
void *LargeLocal_GetBuf(const LargeLocal *local) { (void)local; return scratch; }
void ZN10LargeLocalD1Ev(LargeLocal *local) { (void)local; }
static Bool NET_CompareBaseAdr(netadr_t a, netadr_t b) { return !memcmp(a.ip, b.ip, sizeof a.ip); }
static gentity_s *G_EntityForNum(int index) { return &entities[index]; }
static level_locals_t *G_Level(void) { return &gameLevel; }
static int OnSameTeam(gentity_t *a, gentity_t *b)
{
    return a->client->sess.cs.team == b->client->sess.cs.team;
}

#include "host_route.h"

static void CheckAudience(void)
{
    /* The expected masks are from the native voice relay fixture. */
    static const unsigned masks[2][4] = {{1,2,4,8}, {3,15,6,10}};
    VoicePacket_t frame = {.dataSize = 1};
    for (int dead=0; dead<2; ++dead) {
        deadVoice.current.enabled = dead;
        for (int sender=0; sender<4; ++sender) {
            players[0].sess.sessionState = (sessionState_t)sender;
            for (int listener=0; listener<4; ++listener) {
                players[1].sess.sessionState = players[2].sess.sessionState = (sessionState_t)listener;
                unsigned expected = (masks[dead][sender] >> listener) & 1;
                for (int global=0; global<2; ++global) {
                    globalVoice.current.enabled = global;
                    G_BroadcastVoice(&entities[0], &frame);
                    assert(!peers[0].voicePacketCount);
                    assert(peers[1].voicePacketCount == (expected && (global || listener == 3)));
                    assert(peers[2].voicePacketCount == expected);
                    peers[1].voicePacketCount = peers[2].voicePacketCount = 0;
                }
            }
        }
    }
    echoVoice.current.enabled = 1;
    peers[1].muteList[0] = 1;
    peers[2].sendVoice = 0;
    G_BroadcastVoice(&entities[0], &frame);
    assert(peers[0].voicePacketCount == 1 && !peers[1].voicePacketCount && !peers[2].voicePacketCount);
}

static void CheckVoiceHost(void)
{
    svs.clients = peers;
    svs.time = gameLevel.time = 2000;
    maxClients.current.integer = 3;
    for (int i=0; i<3; ++i) {
        peers[i].state = 4;
        peers[i].sendVoice = 1;
        peers[i].netchan.qport = 200 + i;
        peers[i].netchan.remoteAddress.port = 31000 + i;
        *(gentity_t **)&peers[i].gentity = &entities[i];
        entities[i].s.number = i;
        entities[i].r.inuse = 1;
        entities[i].client = &players[i];
        players[i].sess.cs.team = i == 1 ? TEAM_AXIS : TEAM_ALLIES;
        players[i].sess.sessionState = SESS_STATE_PLAYING;
    }
#if defined(COD2_CODX) && COD2_CODX
    assert(!uplinkSize && !g_voice_initialized);
    byte header[] = {'v',0,200,0,1,sizeof packets[4]};
    memcpy(uplink, header, sizeof header);
    memcpy(uplink + sizeof header, packets[4], sizeof packets[4]);
    uplinkSize = sizeof header + sizeof packets[4];
#else
    assert(uplinkSize > 5 && uplink[4] == 10);
#endif
    msg_t message = {.data = uplink, .cursize = uplinkSize, .readcount = 2};
    serverVoice.current.enabled = 0;
    SV_VoicePacket(peers[0].netchan.remoteAddress, &message);
    assert(!peers[2].voicePacketCount && !players[0].lastVoiceTime);
    serverVoice.current.enabled = 1;
    message.readcount = 2;
    SV_VoicePacket(peers[0].netchan.remoteAddress, &message);
    assert(!message.overflowed && message.readcount == uplinkSize);
    assert(players[0].lastVoiceTime == gameLevel.time);
    assert(!peers[0].voicePacketCount && !peers[1].voicePacketCount);
    assert(peers[2].voicePacketCount == uplink[4]);
    SV_SendClientVoiceData(&peers[2]);
    assert(!peers[2].voicePacketCount && downlinkSize > 3);
    assert(downlink[0] == 'v' && !downlink[1] && downlink[2] == uplink[4]);
    int sent = 5, received = 3;
    for (int i=0; i<uplink[4]; ++i) {
        assert(sent < uplinkSize && received < downlinkSize);
        assert(downlink[received++] == 0);
        const int length = uplink[sent] + 1;
        assert(sent + length <= uplinkSize && received + length <= downlinkSize);
        assert(!memcmp(uplink + sent, downlink + received, length));
        sent += length;
        received += length;
    }
    assert(sent == uplinkSize && received == downlinkSize);
#if !defined(COD2_CODX) || !COD2_CODX
    msg_t reply = {.data = downlink, .cursize = downlinkSize, .readcount = 2};
    CL_VoicePacket(&reply);
    assert(!reply.overflowed && reply.readcount == downlinkSize);
    Voice_Playback();
    assert(Voice_IsClientTalking(0) && RenderVoice());
#endif
    CheckAudience();
    puts("PASS hosted voice relay, payload, team, session, mute and echo");
}
