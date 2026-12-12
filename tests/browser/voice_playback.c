/* Reuse the synthetic packet, player mute and device boundaries of the
 * engine voice fixtures. No microphone, output device or server is opened. */
#define VOICE_RATE_CONTRACT 1
#define main VoiceTest_UnusedMain
#define Record_DestroySample VoiceTest_UnusedDestroy
#include "../voice/playback_init.c"
#undef Record_DestroySample
#undef main
#include "com_random.h"
#include "tone.h"

const dvar_t *winvoice_mic_mute, *winvoice_mic_reclevel, *winvoice_mic_scaler, *winvoice_save_voice;
int mic_old_reclevel, mic_current_reclevel, sampleCount;
char old_rec_source[256];
float voice_current_voicelevel, voice_current_scaler, levelSamples[6];
extern int DSOUNDRecord_DestroySample(void *sample);
int Record_DestroySample(recordingSample_t *sample) { return DSOUNDRecord_DestroySample(sample); }

#include "voice_capture.h"

extern void CheckSoundQuality(void);

int main(void)
{
    CheckSoundQuality();
    imp_speex_nb_mode = (void *)&speex_nb_mode;
    g_encoder_samplerate = 0; /* browser data image */
    voiceEnabled.current.enabled = 1;
    Com_CrtSrand(17);
    Voice_Init();
    CheckCapture();
#if defined(COD2_CODX) && COD2_CODX
    assert(!g_voice_initialized && !driverCalls && !dvarCount);
    assert(!g_decoder && !g_speex_initialized);
    CheckVoiceHost();
    puts("PASS CoD2x skips voice setup");
#else
    assert(g_voice_initialized && g_decoder && g_frame_size == 160 && g_decode_frame_size == 160);
    assert(g_encoder_samplerate == 8192 && driverCalls == 1 && dvarCount == 4);
    assert(Voice_GetVoiceLevel() == 0 && !captureCalls && !mixerCalls);
    muted = 1;
    Deliver(packets[0], sizeof packets[0], 7);
    muted = 0;
    voiceEnabled.current.enabled = 0;
    Deliver(packets[0], sizeof packets[0], 7);
    assert(!RenderVoice() && !Voice_IsClientTalking(7));
    voiceEnabled.current.enabled = 1;

    for (int i = 0; i < 64; ++i)
        Deliver(packets[i], sizeof packets[i], 7);
    assert(Voice_IsClientTalking(7));
    now += 299;
    assert(Voice_IsClientTalking(7));
    now++;
    assert(!Voice_IsClientTalking(7));
    static float pcm[65536 * 2];
    int last = -1;
    for (int offset = 0; offset < 65536; offset += 128) {
        int silent;
        Voice_Playback();
        AudioOutput_Render(pcm + 2 * offset, 128, &silent);
        for (int i = offset; i < offset + 128; ++i) {
            assert(isfinite(pcm[2*i]) && pcm[2*i] == pcm[2*i+1]);
            if (fabsf(pcm[2*i]) > 0.0000001f)
                last = i;
        }
    }
    double hz = DominantFrequency(pcm);
    printf("Voice output %d frames at %.3f Hz\n", last + 1, hz);
    assert(abs(last + 1 - 55125) <= 1 && fabs(hz - 512) <= 0.25);
    for (int i = 0; i < 64; ++i) {
        Deliver(packets[4], sizeof packets[4], i);
        Voice_Playback();
        assert(RenderVoice() && Voice_IsClientTalking(i));
    }
    Voice_Shutdown();
    now += 300;
    Deliver(packets[0], sizeof packets[0], 7);
    assert(!RenderVoice() && !Voice_IsClientTalking(7) && !g_decoder && !g_speex_initialized);
    dvarCount = 0;
    Voice_Init();
    CheckVoiceHost();
    Deliver(packets[4], sizeof packets[4], 0);
    assert(RenderVoice() && driverCalls == 2);
    Voice_Shutdown();
    driverAvailable = 0;
    dvarCount = 0;
    Voice_Init();
    assert(!g_voice_initialized && !g_decoder && !g_speex_initialized);
    assert(!captureCalls && !mixerCalls);
    puts("PASS stock voice playback, mute, talk indicator, restart and output failure");
#endif
    Voice_Shutdown();
    return 0;
}
