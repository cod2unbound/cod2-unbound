/* Keep the real SDL callback, replacing just the device boundary. */
#include <assert.h>
#include <SDL2/SDL.h>
#include <emscripten/em_asm.h>

static SDL_AudioSpec requested;
static SDL_AudioDeviceID OpenTestDevice(const char *name, int capture, const SDL_AudioSpec *want,
                                        SDL_AudioSpec *obtained, int changes)
{
    assert(!name && !capture && !obtained && !changes);
    EM_ASM({
        const sdl = Module['SDL2'] || (Module['SDL2'] = {});
        sdl.audio = {scriptProcessorNode: {onaudioprocess: () => {}}};
        sdl.audio.silenceTimer = setInterval(() => {}, 1000);
    });
    requested = *want;
    return 1;
}

static void CloseTestDevice(SDL_AudioDeviceID device)
{
    /* SDL releases the mix buffer at close. Neither callback can still own it. */
    assert(device == 1);
    int stopped = EM_ASM_INT({
        const audio = Module['SDL2'].audio;
        const stopped = audio.scriptProcessorNode.onaudioprocess === null &&
                        audio.silenceTimer === undefined;
        clearInterval(audio.silenceTimer);
        delete Module['SDL2'].audio;
        return +stopped;
    });
    assert(stopped);
}

#define SDL_OpenAudioDevice OpenTestDevice
#define SDL_InitSubSystem(flags) 0
#define SDL_PauseAudioDevice(device, pause) ((void)0)
#define SDL_CloseAudioDevice CloseTestDevice
#define SDL_QuitSubSystem(flags) ((void)0)
#define AIL_open_digital_driver Test_OpenDriver
#include "platform/macos_audio.c"

void CheckSoundQuality(void)
{
    /* A second of PCM should last one callback second at every menu rate.
       Keep the source rate fixed so a mixer/device mismatch is observable. */
    static int16_t source[11025];
    for (int i = 0; i < 11025; ++i)
        source[i] = 8192;
    for (int rate = 11025; rate <= 44100; rate *= 2) {
        void *driver = Test_OpenDriver(rate, 16, 2, 0);
        assert(driver && requested.freq == rate && requested.callback);
        assert(requested.format == AUDIO_F32SYS && requested.channels == 2);
        void *sample = AIL_allocate_sample_handle(driver);
        assert(sample);
        AIL_set_sample_type(sample, 1, 0);
        AIL_set_sample_address(sample, source, sizeof source);
        AIL_set_sample_playback_rate(sample, 11025);
        AIL_resume_sample(sample);
        int last = -1;
        for (int base = 0; base < requested.freq + 256; base += 128) {
            float pcm[128 * 2];
            requested.callback(requested.userdata, (Uint8 *)pcm, sizeof pcm);
            for (int i = 0; i < 128; ++i)
                if (fabsf(pcm[2*i]) > 0.001f)
                    last = base + i;
        }
        assert(last + 1 == requested.freq && AIL_sample_status(sample) == AUDIO_DONE);
        AIL_release_sample_handle(sample);
        AIL_shutdown();
    }
    puts("PASS Sound Quality plays one second at 11, 22 and 44 kHz");
}

void *VoiceRate_OpenDigitalDriver(int rate, int bits, int channels, int flags)
{
    output_device = 1;
    void *result = Test_OpenDriver(rate, bits, channels, flags);
    output_device = 0;
    return result;
}

int AudioOutput_Render(float *pcm, unsigned int frames, int *silent)
{
    Render(NULL, (Uint8 *)pcm, frames * 2 * sizeof(float));
    *silent = 1;
    for (unsigned int i = 0; i < frames * 2; ++i)
        if (fabsf(pcm[i]) > 0.000001f)
            *silent = 0;
    return 0;
}
