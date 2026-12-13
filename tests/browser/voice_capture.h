/* Included after the receive fixture. The input and final datagram go
 * through synthetic endpoints. Nothing accesses a microphone or socket. */
#include <emscripten/emscripten.h>

clientActive_t clients[1];
static clientConnection_t connection;
const clientConnection_t *clc = &connection;
const clientActive_t *cl = clients;
void *imp_cl = &cl, *imp_clc = &clc;
static qkey_t bindings[256];
qkey_t *keys = bindings;
static dvar_t serverVoice, talking, quality, showSend;
const dvar_t *sv_voice = &serverVoice, *cl_talking = &talking, *cl_showSend = &showSend;
static const dvar_t *qualityPtr = &quality;
void *imp_sv_voiceQuality = &qualityPtr;
char enc_buffer[4096];
short partial_audio_buffer[640];
int enc_buffer_pos, samples_in_partial_audio_buffer;
static int connectionRate, packetsSent, framesSent;

extern void MSG_Init(msg_t *, byte *, int);
extern void MSG_WriteString(msg_t *, const char *);
extern void MSG_WriteByte(msg_t *, int);
extern void MSG_WriteShort(msg_t *, int);
extern void MSG_WriteData(msg_t *, const void *, int);
extern int Encode_GetFrameSize(void);
extern int Encode_Sample(short *, char *, int);

void Com_Memset(void *destination, int value, int count)
{
    memset(destination, value, count);
}

int Dvar_GetInt(const char *name)
{
    assert(!strcmp(name, "rate"));
    return connectionRate;
}

#include "voice_host.h"

void NET_OutOfBandVoiceData(netsrc_t socket, netadr_t address, byte *bytes, int length)
{
    if (socket == NS_SERVER) {
        assert(address.port == peers[2].netchan.remoteAddress.port);
        assert(length > 0 && length <= sizeof downlink);
        memcpy(downlink, bytes, length);
        downlinkSize = length;
        return;
    }
    assert(socket == NS_CLIENT1 && length > 5);
    if (!packetsSent) {
        assert(length <= sizeof uplink);
        memcpy(uplink, bytes, length);
        uplinkSize = length;
    }
    assert(bytes[0] == 'v' && !bytes[1] && bytes[2] == 200 && !bytes[3]);
    assert(bytes[4] > 0 && bytes[4] <= 10);
    int pos = 5;
    for (int i = 0; i < bytes[4]; ++i) {
        assert(pos < length);
        int size = bytes[pos++];
        assert(size > 0 && pos + size <= length);
        pos += size;
    }
    assert(pos == length);
    ++packetsSent;
    framesSent += bytes[4];
}

#include "client_send.h"

static void CheckCapture(void)
{
    EM_ASM({
        Module['voiceInput'] = ({
            starts:0, stops:0, frames:1,
            start(sink) {
                ++this.starts;
                this.sink = sink;
                if (this.frames < 0) sink.stop();
                else this.send(this.frames);
            },
            stop() { ++this.stops; this.sink.stop(); },
            send(count, age = 0) {
                const pcm = Int16Array.from({length:160}, (_,i) => (i&8) ? 4096 : -4096);
                for (let i=0; i<count; ++i) this.sink.push(pcm, age);
            }
        });
    });
    ClientVoicePacket_t packet = {0};
    connection.netchan.sock = NS_CLIENT1;
    connection.qport = 200;
    serverVoice.current.enabled = 1;
    quality.current.integer = 4;
    connectionRate = 5000;
    IN_TalkDown();
    assert(IsTalking());
    keys[100].down = 1;
    keys[100].binding = "+talk";
    Voice_GetLocalVoiceData(&packet); /* disconnected */
    connection.state = CA_ACTIVE;
    connection.demoplaying = 1;
    Voice_GetLocalVoiceData(&packet);
    connection.demoplaying = 0;
    clients[0].keyCatchers = 8;
    Voice_GetLocalVoiceData(&packet);
    clients[0].keyCatchers = 0;
    serverVoice.current.enabled = 0;
    Voice_GetLocalVoiceData(&packet);
    serverVoice.current.enabled = 1;
    voiceEnabled.current.enabled = 0;
    Voice_GetLocalVoiceData(&packet);
    voiceEnabled.current.enabled = 1;
    connectionRate = 4999;
    Voice_GetLocalVoiceData(&packet);
    connectionRate = 5000;
    keys[100].binding = "+forward";
    Voice_GetLocalVoiceData(&packet);
    keys[100].binding = "+talk";
    keys[100].down = 0;
    Voice_GetLocalVoiceData(&packet);
    assert(!EM_ASM_INT({ return Module['voiceInput'].starts; }));
    keys[100].down = 1;
    Voice_GetLocalVoiceData(&packet);
#if defined(COD2_CODX) && COD2_CODX
    assert(!EM_ASM_INT({ return Module['voiceInput'].starts; }));
    IN_TalkUp();
#else
    assert(EM_ASM_INT({ return Module['voiceInput'].starts; }) == 1);
    assert(voice_current_voicelevel == 4096 && Voice_GetVoiceLevel() > 0);
    assert(clients[0].voicePacketCount == 1 && !packetsSent);
    ((dvar_t *)winvoice_mic_reclevel)->current.value = 32767.5f;
    ((dvar_t *)winvoice_mic_scaler)->current.value = 2;
    ((dvar_t *)winvoice_mic_mute)->current.enabled = 0;
    EM_ASM({ /* Only the newest ten fit. One of those is already stale. */
        Module['voiceInput'].send(4, 201);
        Module['voiceInput'].send(9); });
    Voice_GetLocalVoiceData(&packet);
    assert(voice_current_voicelevel == 3072 && voice_current_scaler == 1.5f);
    assert(packetsSent == 1 && framesSent == 10 && !clients[0].voicePacketCount);
    assert(RenderVoice());
    ((dvar_t *)winvoice_mic_mute)->current.enabled = 1;
    ((dvar_t *)winvoice_mic_scaler)->current.value = .25f;
    EM_ASM({ Module['voiceInput'].send(3); });
    Voice_GetLocalVoiceData(&packet);
    assert(voice_current_voicelevel == 1024 && voice_current_scaler == .5f);
    assert(clients[0].voicePacketCount == 3 && !RenderVoice());
    IN_TalkUp();
    keys[100].down = 0;
    clients[0].serverTime = 199;
    Voice_GetLocalVoiceData(&packet);
    assert(!Voice_GetVoiceLevel() && packetsSent == 1);
    clients[0].serverTime = 200;
    Voice_GetLocalVoiceData(&packet);
    assert(packetsSent == 2 && framesSent == 13 && !clients[0].voicePacketCount);
    assert(EM_ASM_INT({ return Module['voiceInput'].stops; }) == 1);
    EM_ASM({ Module['voiceInput'].frames = -1; });
    IN_TalkDown();
    keys[100].down = 1;
    for (int i=0; i<10; ++i) Voice_GetLocalVoiceData(&packet);
    assert(EM_ASM_INT({ return Module['voiceInput'].starts; }) == 2);
    IN_TalkUp();
    Voice_GetLocalVoiceData(&packet);
    EM_ASM({ Module['voiceInput'].frames = 1; });
    IN_TalkDown();
    Voice_GetLocalVoiceData(&packet);
    assert(clients[0].voicePacketCount == 1);
    connection.state = CA_DISCONNECTED;
    Voice_GetLocalVoiceData(&packet);
    assert(!clients[0].voicePacketCount && framesSent == 13);
    assert(EM_ASM_INT({ return Module['voiceInput'].stops; }) == 3);
    IN_TalkUp();
    puts("PASS held voice binding, Speex encode, meter, monitor, transmit and cancellation");
#endif
}
