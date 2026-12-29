#include "common_types.h"
#include "imports.h"
#include "bytematch.h"
#include <stdio.h>

/* The shared software mixer can receive speech without an input device. */
#if (defined(__APPLE__) && defined(COD2_X64)) || COD2_LINUX_CLIENT || COD2_HOSTED
#define VOICE_OPTIONAL_CAPTURE 1
#else
#define VOICE_OPTIONAL_CAPTURE 0
#endif

int g_voice_initialized = 0x0;

#if COD2_HOSTED
#include "win_voice/01.inc"
#else
extern const dvar_t *Dvar_RegisterBool(const char *name, int defaultValue, int flags);
extern const dvar_t *Dvar_RegisterFloat(const char *name, float defaultValue, float min, float max, int flags);
#endif
extern int Record_Init(int callInit, const void *handle);
#if COD2_RECONCILED
extern int Sound_Init(const unsigned char *);
#else
extern void Sound_Init(int freq);
#endif
extern Bool Encode_Init(int freq);
extern unsigned char Decode_Init(int freq);
extern void Record_Shutdown(void);
extern Bool Encode_Shutdown(void);
extern void Decode_Shutdown(void);
extern void Sound_Shutdown(void);
extern dsound_sample_t *Sound_NewSample(void);
extern void Sound_SampleFrame(dsound_sample_t *sample);
extern int Sound_DestroySample(dsound_sample_t *sample);
extern int Sound_UpdateSample(dsound_sample_t *sample, char *data, unsigned int size);
extern void Sound_Frame(void);
extern void Record_Frame(void);
extern int Record_Start(recordingSample_t *sample);
extern int Record_Stop(recordingSample_t *sample);
extern recordingSample_t *Record_NewSample(void);
extern int Record_DestroySample(recordingSample_t *sample);
#if defined(COD2_X64)
extern int mixerGetRecordSource(char *);
#else
extern void mixerGetRecordSource(char *source);
#endif
#if defined(COD2_X64)
extern int mixerSetRecordSource(const char *);
#else
extern void mixerSetRecordSource(const char *source);
#endif
extern int mixerGetRecordLevel(const char *source);
#if defined(COD2_X64)
extern int mixerSetRecordLevel(const char *, int);
#else
extern void mixerSetRecordLevel(const char *source, int level);
#endif
#if defined(COD2_X64)
extern int mixerSetMicrophoneMute(int);
#else
extern void mixerSetMicrophoneMute(int mute);
#endif
extern int Sys_Milliseconds(void);
extern int Decode_Sample(char *inData, int inSize, short *outData, int maxOutSize);

extern byte *voice_freq_ptr;
extern byte *voice_maxframe_ptr;
#if COD2_RECONCILED
extern int g_current_bandwidth_setting;
extern int g_frame_size;
#endif

#if COD2_APPLE_SDK
const dvar_t *winvoice_mic_mute;
const dvar_t *winvoice_mic_reclevel;
const dvar_t *winvoice_save_voice;
const dvar_t *winvoice_mic_scaler;
#if COD2_LINUX_CLIENT
/* The typed BSS already owns these two pointer-width slots on ELF. */
extern intptr_t mic_old_reclevel;
extern intptr_t mic_current_reclevel;
#else
int mic_old_reclevel;
int mic_current_reclevel;
#endif
char old_rec_source[256];
float voice_current_voicelevel;
float voice_current_scaler;
#else
extern const dvar_t *winvoice_mic_mute;
extern const dvar_t *winvoice_mic_reclevel;
extern const dvar_t *winvoice_save_voice;
extern const dvar_t *winvoice_mic_scaler;
extern int mic_old_reclevel;
extern int mic_current_reclevel;
extern char old_rec_source[256];
extern float voice_current_voicelevel;
extern float voice_current_scaler;
#endif
extern int g_voice_initialized;
#if COD2_APPLE_SDK
float levelSamples[6];
int sampleCount;
#else
extern float levelSamples[6];
extern int sampleCount;
#endif
static int count;
static Bool recording;
static Bool playing;
static recordingSample_t *currentRecordingSample;
#if VOICE_OPTIONAL_CAPTURE || (COD2_WINDOWS_NATIVE && COD2_X64)
static Bool voice_recording_initialized;
#endif
static int mic_current_mute;

static short unsigned int *(*s_clientSamples[128])[4];
static int s_clientTalkTime[64];

Bool Voice_Init(void);
float Voice_GetVoiceLevel(void);
void Voice_Playback(void);
void Voice_IncomingVoiceData(int talker, unsigned char *data, int packetDataSize);
Bool Voice_IsClientTalking(int clientNum);
void Voice_Shutdown(void);
int Voice_GetLocalVoiceData(ClientVoicePacket_t *voiceData);

Bool Voice_Init(void)
{
    int *freq;
    int i;
    int level;

#if COD2_RECONCILED && defined(COD2_CODX) && COD2_CODX
    /* CoD2x turns voice chat off: its client returns at once from the Windows
       function that opens and levels the microphone (0x4b8dd0), so voice is never
       set up, and it drops incoming voice (CL_ConnectionlessPacket). */
    return 0;
#endif

    winvoice_mic_mute = Dvar_RegisterBool("winvoice_mic_mute", 1, 0x1001);
    winvoice_mic_reclevel = Dvar_RegisterFloat("winvoice_mic_reclevel", 65535.0f, 0.0f, 65535.0f, 0x1001);
    winvoice_save_voice = Dvar_RegisterBool("winvoice_save_voice", 0, 0x1001);
    winvoice_mic_scaler = Dvar_RegisterFloat("winvoice_mic_scaler", 1.0f, 0.25f, 2.0f, 0x1001);

#if COD2_RECONCILED
    /* Mac 1.3 GOT slot 0x1acd9fd names g_current_bandwidth_setting. */
    freq = &g_current_bandwidth_setting;
#else
    freq = *(int **)&voice_freq_ptr;
#endif
    *freq = 0;

#if VOICE_OPTIONAL_CAPTURE
    /* Playback remains available when native microphone capture is absent. */
#if COD2_HOSTED
#include "win_voice/02.inc"
#else
    voice_recording_initialized = Record_Init(0, 0);
#endif
    if (!voice_recording_initialized) {
        if (!Sound_Init(0))
            return 0;
    } else
#elif COD2_WINDOWS_NATIVE && COD2_X64
    voice_recording_initialized = Record_Init(0, 0);
    if (!Sound_Init(0)) {
        if (voice_recording_initialized)
            Record_Shutdown();
        voice_recording_initialized = 0;
        return 0;
    }
#elif COD2_WINDOWS_NATIVE
    {
        /* DirectSound binds to the game window. */
        extern void *Win_GameWindow(void);
        void *window = Win_GameWindow();
        if (!Record_Init(0, window))
            return 0;
        Sound_Init((const unsigned char *)window);
    }
#else
    if (!Record_Init(0, 0))
        return 0;
#endif

#if !COD2_WINDOWS_NATIVE
    Sound_Init(0);
#endif
    Encode_Init(*freq);
    Decode_Init(*freq);

#if VOICE_OPTIONAL_CAPTURE || (COD2_WINDOWS_NATIVE && COD2_X64)
    if (voice_recording_initialized) {
#endif
    mixerGetRecordSource(old_rec_source);
    mixerSetRecordSource("Mic");
    mic_old_reclevel = mixerGetRecordLevel("Mic");

    level = (unsigned short)(int)winvoice_mic_reclevel->current.value;
    mic_current_reclevel = level;

    level = (unsigned short)(int)winvoice_mic_reclevel->current.value;
    mixerSetRecordLevel("Mic", level);

    mic_current_mute = winvoice_mic_mute->current.enabled;
    mixerSetMicrophoneMute(mic_current_mute);
#if VOICE_OPTIONAL_CAPTURE || (COD2_WINDOWS_NATIVE && COD2_X64)
    }
#endif

    g_voice_initialized = 1;

    memset(s_clientTalkTime, 0, sizeof(s_clientTalkTime));

    for (i = 0; i < 64; i++) {
        s_clientSamples[i] = (unsigned short *(*)[4])(Sound_NewSample());
    }

    return 0;
}

float Voice_GetVoiceLevel(void)
{
    float result;
    int idx;
    int i;

    if (!g_voice_initialized)
        return 0.0f;
#if VOICE_OPTIONAL_CAPTURE && !COD2_HOSTED
    if (!voice_recording_initialized)
        return 0.0f;
#endif

    idx = sampleCount % 6;
    result = voice_current_voicelevel / 32767.0f / 6.0f;
    levelSamples[idx] = result;
    sampleCount++;

    result = 0.0f;
    for (i = 0; i < 6; i++) {
        result += levelSamples[i];
    }

    return result;
}

void Voice_Playback(void)
{
    int level;
    int i;

    if (!g_voice_initialized)
        return;

#if VOICE_OPTIONAL_CAPTURE || (COD2_WINDOWS_NATIVE && COD2_X64)
    if (voice_recording_initialized) {
#endif
    level = (unsigned short)(int)winvoice_mic_reclevel->current.value;
    if (mic_current_mute != winvoice_mic_mute->current.enabled) {
        mic_current_mute = winvoice_mic_mute->current.enabled;
        mixerSetMicrophoneMute(mic_current_mute);
    }
    if (level != mic_current_reclevel) {
        mic_current_reclevel = level;
        level = (unsigned short)(int)winvoice_mic_reclevel->current.value;
        mixerSetRecordLevel("Mic", level);
    }
#if VOICE_OPTIONAL_CAPTURE || (COD2_WINDOWS_NATIVE && COD2_X64)
    }
#endif

    for (i = 0; i < 64; i++) {
        Sound_SampleFrame((dsound_sample_t *)s_clientSamples[i]);
    }

    Sound_Frame();
}

void Voice_IncomingVoiceData(int talker, unsigned char *data, int packetDataSize)
{
    short decodedData[4096];
    int talkerIdx;
    int processedBytes;
    int maxFrameSize;
    int remaining;
    int bytesToProcess;
    int decodedLen;
    FILE *fptr;

#if COD2_WINDOWS_NATIVE
    if (!g_voice_initialized || (unsigned)talker >= 64)
        return;
#elif VOICE_OPTIONAL_CAPTURE
    if (!g_voice_initialized)
        return;
#endif
    if (!playing)
        playing = 1;

    talkerIdx = (unsigned char)talker;
    s_clientTalkTime[talkerIdx] = Sys_Milliseconds();

    decodedLen = 0;
    if (packetDataSize > 0) {
        processedBytes = 0;
#if COD2_RECONCILED
        maxFrameSize = g_frame_size;
        if (maxFrameSize <= 0)
            return;
#else
        maxFrameSize = *(int *)voice_maxframe_ptr;
#endif

        while (processedBytes < packetDataSize) {
            remaining = packetDataSize - processedBytes;
            bytesToProcess = remaining < maxFrameSize ? remaining : maxFrameSize;

            decodedLen = Decode_Sample((char *)(data + processedBytes), bytesToProcess, decodedData, maxFrameSize);
            if (decodedLen > 0) {
                Sound_UpdateSample((dsound_sample_t *)s_clientSamples[talkerIdx], (char *)decodedData, decodedLen);
            }
            processedBytes += bytesToProcess;
        }
    }

    if (winvoice_save_voice->current.enabled) {
#if defined(COD2_X64)
        fptr = fopen("voice.wav", "ab");
#else
        fptr = fopen("voice.wav", "a");
#endif
        if (fptr != NULL) {
            fwrite(decodedData, decodedLen, 1, fptr);
            fclose(fptr);
        }
    }
}

Bool Voice_IsClientTalking(int clientNum)
{
    return (Sys_Milliseconds() - s_clientTalkTime[clientNum]) <= 299;
}

void Voice_Shutdown(void)
{
    int i;

    if (!g_voice_initialized)
        return;

    for (i = 0; i < 64; i++) {
        Sound_DestroySample((dsound_sample_t *)s_clientSamples[i]);
    }

#if COD2_HOSTED
    Host_StopVoice();
#else
    if (recording) {
        Record_Stop(currentRecordingSample);
        Record_DestroySample(currentRecordingSample);
        recording = 0;
    }

#if VOICE_OPTIONAL_CAPTURE || (COD2_WINDOWS_NATIVE && COD2_X64)
    if (voice_recording_initialized)
#endif
    Record_Shutdown();
#endif
    Encode_Shutdown();
    Decode_Shutdown();
    Sound_Shutdown();

#if VOICE_OPTIONAL_CAPTURE || (COD2_WINDOWS_NATIVE && COD2_X64)
    if (voice_recording_initialized) {
#endif
    mixerSetMicrophoneMute(1);
    mixerSetRecordLevel("Mic", (unsigned short)mic_old_reclevel);
    mixerSetRecordSource(old_rec_source);
#if VOICE_OPTIONAL_CAPTURE || (COD2_WINDOWS_NATIVE && COD2_X64)
    }
    voice_recording_initialized = 0;
#endif

    g_voice_initialized = 0;
}

int Voice_GetLocalVoiceData(ClientVoicePacket_t *voiceData)
{
#if COD2_HOSTED
    (void)voiceData;
    if (g_voice_initialized) Host_VoiceFrame();
    return 0;
#else
    float scaler;

    if (!g_voice_initialized)
        return 0;
#if VOICE_OPTIONAL_CAPTURE || (COD2_WINDOWS_NATIVE && COD2_X64)
    if (!voice_recording_initialized)
        return 0;
#endif

    if (!recording) {
        currentRecordingSample = Record_NewSample();
        Record_Start(currentRecordingSample);
        recording = 1;
        count++;
    }

    scaler = winvoice_mic_scaler->current.value;
    if (scaler != voice_current_scaler) {
        voice_current_scaler = scaler;
        if (scaler < 0.5f)
            voice_current_scaler = 0.5f;
        else if (scaler > 1.5f)
            voice_current_scaler = 1.5f;
    }

    Record_Frame();
    return 0;
#endif
}
