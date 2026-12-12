/* The page owns microphone permission and the audio graph. The game thread
 * owns the mixer, talk binding, encoder and packet buffer. */
#include "common_types.h"
#include "cod2_host.h"
#include <emscripten/emscripten.h>
#include <emscripten/threading.h>
#include <stdint.h>
#include <string.h>

extern const clientConnection_t *clc;
extern clientActive_t clients[1];
extern qkey_t *keys;
extern const dvar_t *winvoice_mic_mute, *winvoice_mic_reclevel, *winvoice_mic_scaler;
extern float voice_current_voicelevel, voice_current_scaler, levelSamples[6];
extern int sampleCount, samples_in_partial_audio_buffer;
extern Bool IsTalking(void);
extern int Voice_SendVoiceData(void);
extern int CL_GetKeyCatchers(void);
extern int I_stricmp(const char *a, const char *b);
extern void CL_VoiceTransmit(void);
extern int Record_QueueAudioDataForEncoding(audioSample_t *sample);
extern void *DSound_NewSample(void);
extern int DSound_UpdateSample(void *handle, char *data, unsigned int length);
extern int DSOUNDRecord_DestroySample(void *sample);

enum { VOICE_FRAME = 160, VOICE_BATCH = 10 };
static int attempted, listening;
static void *monitor;

static void StartInput(void)
{
    MAIN_THREAD_EM_ASM({ Module['voiceInput'].start(); });
}

static void StopInput(void)
{
    MAIN_THREAD_EM_ASM({ Module['voiceInput'].stop(); });
}

static int ReadInput(int16_t *pcm)
{
    return MAIN_THREAD_EM_ASM_INT({
        return Module['voiceInput'].read(HEAP16, $0 >>> 1, $1);
    }, pcm, VOICE_BATCH);
}

static int TalkHeld(void)
{
    /* A console +talk command alone must never open the microphone. */
    if (!IsTalking() || !keys) return 0;
    for (int i = 1; i < 256; ++i)
        if (keys[i].down && keys[i].binding && !I_stricmp(keys[i].binding, "+talk"))
            return 1;
    return 0;
}

static void ReleaseInput(void)
{
    if (listening) StopInput();
    listening = 0;
    if (monitor) DSOUNDRecord_DestroySample(monitor);
    monitor = NULL;
    voice_current_voicelevel = 0;
    samples_in_partial_audio_buffer = sampleCount = 0;
    memset(levelSamples, 0, sizeof levelSamples);
}

void Host_StopVoice(void)
{
    ReleaseInput();
    attempted = 0;
    clients[0].voicePacketCount = 0;
}

static void QueueInput(int16_t *pcm)
{
    const float gain = winvoice_mic_reclevel->current.value / 65535.0f;
    const float scale = winvoice_mic_scaler->current.value;
    voice_current_scaler = scale < .5f ? .5f : scale > 1.5f ? 1.5f : scale;
    for (int i = 0; i < VOICE_FRAME; ++i)
        pcm[i] = (int16_t)(pcm[i] * gain);

    /* Mic mute controls local playback only, as on the native mixer. */
    if (winvoice_mic_mute->current.enabled) {
        if (monitor) DSOUNDRecord_DestroySample(monitor);
        monitor = NULL;
    } else {
        if (!monitor) monitor = DSound_NewSample();
        if (monitor) DSound_UpdateSample(monitor, (char *)pcm, VOICE_FRAME * sizeof *pcm);
    }
    audioSample_t block = { .buffer = (unsigned char *)pcm, .lengthInSamples = VOICE_FRAME,
        .lengthInBytes = VOICE_FRAME * sizeof *pcm, .bytesPerSample = 2,
        .channels = 1, .frequency = 8192 };
    Record_QueueAudioDataForEncoding(&block);
}

void Host_VoiceFrame(void)
{
    if (!attempted && !clients[0].voicePacketCount && !IsTalking()) return;
    if (!clc || clc->state != CA_ACTIVE || clc->demoplaying ||
        CL_GetKeyCatchers() || !Voice_SendVoiceData()) {
        Host_StopVoice();
        return;
    }
    if (!TalkHeld()) {
        if (attempted) ReleaseInput();
        attempted = 0;
        CL_VoiceTransmit();
        return;
    }
    if (!attempted) {
        attempted = listening = 1;
        StartInput();
    }
    if (!listening) return; /* No re-prompt until release. */
    int16_t pcm[VOICE_FRAME * VOICE_BATCH];
    int count = ReadInput(pcm);
    if (count < 0 || count > VOICE_BATCH) {
        ReleaseInput();
        return;
    }
    for (int i = 0; i < count; ++i)
        QueueInput(pcm + i * VOICE_FRAME);
}
