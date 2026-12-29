/* Exercise the client's real SDL playback and recording callbacks. The test
 * supplies the talk key and inspects mono PCM where the encoder receives it. */
#include "platform/macos_audio.h"
#include "platform/macos_record.h"
#include <SDL2/SDL.h>
#include <inttypes.h>
#include <math.h>
#include <stdlib.h>
#include <unistd.h>

#if !COD2_LINUX_CLIENT
#error Use the Linux client compile database
#endif

extern int DSound_Init(int channels, const unsigned char *handle);
extern void *DSound_NewSample(void);
extern int DSound_UpdateSample(void *handle, char *data, unsigned int length);
extern void DSound_Shutdown(void);
extern int DSOUNDRecord_Init(int initialize, const void *handle);
extern void *DSOUNDRecord_NewSample(void);
extern int DSOUNDRecord_Start(void *sample);
extern int DSOUNDRecord_Stop(void *sample);
extern int DSOUNDRecord_DestroySample(void *sample);
extern void DSOUNDRecord_Frame(void);
extern void DSOUNDRecord_Shutdown(void);
extern int mixerSetRecordLevel(const char *source, int level);

#define CHECK(expr) do { if (!(expr)) { \
    fprintf(stderr, "audio.c:%d failed %s (%s, %s)\n", __LINE__, #expr, AIL_last_error(), SDL_GetError()); \
    exit(1); \
} } while (0)

enum { GAME = 1, VOICE = 2, WINDOW = 256, RATE = 8192 };
static int talking, pulse, expected, matches, captured, used;
static int16_t window[WINDOW], voicePCM[2048];
static double gameLevel, voiceLevel;
static void *voice;

int Voice_SendVoiceData(void) { return talking; }

/* These two test frequencies occupy distinct integral bins. Phase and
 * resampling latency are arbitrary, so measure both quadratures. */
static double amplitude(unsigned hz)
{
    double re = 0, im = 0;
    for (unsigned i = 0; i < WINDOW; ++i) {
        double angle = 2 * M_PI * hz * i / RATE;
        re += window[i] * cos(angle);
        im += window[i] * sin(angle);
    }
    return 2 * hypot(re, im) / WINDOW;
}

static int capture(MacRecordBlock *block)
{
    CHECK(block->frequency == RATE && block->channels == 1 && !block->stereo);
    CHECK(block->bytesPerSample == 2 && !block->sampleOffset && block->lengthInSamples > 0);
    CHECK(block->lengthInBytes == block->lengthInSamples * 2);
    for (int i = 0; i < block->lengthInSamples; ++i) {
        int16_t value = ((int16_t *)block->buffer)[i];
        if (!expected || !pulse) CHECK(value == 0);
        ++captured;
        window[used++] = value;
        if (used == WINDOW) {
            used = 0;
            gameLevel = amplitude(512);
            voiceLevel = amplitude(1024);
            int gameOK = expected & GAME ? gameLevel > 500 : gameLevel < 150;
            int voiceOK = expected & VOICE ? voiceLevel > 500 : voiceLevel < 150;
            matches = gameOK && voiceOK ? matches + 1 : 0;
        }
    }
    return 1;
}

static int (*callback)(MacRecordBlock *) = capture;
void *const imp_current_audioCallback = &callback;

static void phase(const char *name, int tones)
{
    expected = pulse ? tones : 0;
    used = matches = 0;
    MacAudioStats before, after;
    MacAudio_GetStats(&before);
    Uint64 deadline = SDL_GetTicks64() + 8000;
    do {
        if (voice) {
            int accepted = DSound_UpdateSample(voice, (char *)voicePCM, sizeof voicePCM);
            CHECK(accepted == 0 || accepted == sizeof voicePCM);
        }
        SDL_Delay(10);
        DSOUNDRecord_Frame();
        MacAudio_GetStats(&after);
    } while ((matches < 3 || after.audible_frames == before.audible_frames) && SDL_GetTicks64() < deadline);
    printf("%s captured=%d consecutive=%d levels(512,1024)=%.1f,%.1f audible=%" PRIu64 "\n",
           name, captured, matches, gameLevel, voiceLevel, after.audible_frames - before.audible_frames);
    CHECK(matches >= 3 && after.audible_frames > before.audible_frames);
    CHECK(after.callbacks > before.callbacks && !after.lock_misses);
}

/* The runner verifies the private PulseAudio graph between phases. */
static void request(const char *action)
{
    puts(action);
    CHECK(getchar() == '\n');
}

int main(void)
{
    setbuf(stdout, NULL);
    alarm(70);
    const char *driver = getenv("SDL_AUDIODRIVER");
    CHECK(driver && (!strcmp(driver, "pulseaudio") || !strcmp(driver, "dummy")));
    pulse = !strcmp(driver, "pulseaudio");
    if (pulse) CHECK(getenv("PULSE_SERVER") && !strncmp(getenv("PULSE_SERVER"), "unix:", 5));
    CHECK(AIL_startup(0));
    void *output = AIL_open_digital_driver(44100, 16, 2, 0);
    CHECK(output && !strcmp(SDL_GetCurrentAudioDriver(), driver));
    CHECK(DSound_Init(1, NULL) && DSOUNDRecord_Init(1, NULL));
    void *record = DSOUNDRecord_NewSample();
    CHECK(record && DSOUNDRecord_Start(record) == 0);

    static int16_t pcm[44100];
    for (int i = 0; i < 44100; ++i)
        pcm[i] = (int16_t)(6000 * sin(2 * M_PI * 512 * i / 44100));
    for (int i = 0; i < 2048; ++i)
        voicePCM[i] = (int16_t)(5000 * sin(2 * M_PI * 1024 * i / RATE));
    void *game = AIL_allocate_sample_handle(output);
    CHECK(game);
    AIL_set_sample_type(game, 1, 0);
    AIL_set_sample_address(game, pcm, sizeof pcm);
    AIL_set_sample_playback_rate(game, 44100);
    AIL_set_sample_loop_count(game, 0);
    AIL_resume_sample(game);
    for (int i = 0; i < 25; ++i) { DSOUNDRecord_Frame(); SDL_Delay(10); }
    CHECK(!captured);
    talking = 1;
    phase("game", GAME);
    voice = DSound_NewSample();
    CHECK(voice);
    phase("overlap", GAME | VOICE);
    AIL_stop_sample(game);
    phase("voice", VOICE);
    CHECK(mixerSetRecordLevel(NULL, 0) == 0);
    phase("zero capture gain", 0);
    CHECK(mixerSetRecordLevel(NULL, 65535) == 0);
    phase("restored gain", VOICE);

    CHECK(DSOUNDRecord_Stop(record) == 0);
    int prior = captured;
    for (int i = 0; i < 60; ++i) { DSOUNDRecord_Frame(); SDL_Delay(10); }
    CHECK(captured == prior);
    if (pulse) request("CHECK_CLOSED");
    CHECK(DSOUNDRecord_DestroySample(voice));
    voice = NULL;
    AIL_resume_sample(game);
    CHECK(DSOUNDRecord_Start(record) == 0);
    phase("capture restarted", GAME);
    if (pulse) {
        request("REPLACE_SOURCE");
        voice = DSound_NewSample();
        CHECK(voice);
        phase("new signal after source replacement", GAME | VOICE);
        request("CHECK_REOPENED");
    }
    DSOUNDRecord_Shutdown();
    AIL_release_sample_handle(game);
    DSound_Shutdown();
    AIL_shutdown();
    CHECK(!(SDL_WasInit(SDL_INIT_AUDIO) & SDL_INIT_AUDIO));
    printf("PASS %s output and capture%s\n", driver, pulse ? " via private loopback" : " (silent input only)");
    return 0;
}
