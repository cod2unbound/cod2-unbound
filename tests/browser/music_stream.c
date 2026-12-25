/* Run with a local long MP3. Compare the browser mixer with its former
 * whole-track path without opening an audio device or shipping game data. */
#include <assert.h>
#include "platform/macos_audio.c"

FILE *FS_FileOpen(const char *name, const char *mode) { return fopen(name, mode); }

static void CompareMix(MacAudioSample *sample, MacAudioStream *reference, size_t frames)
{
    MacAudioStream *actual = sample->stream;
    float expected[2048], output[2048];
    while (frames) {
        size_t count = frames > 1024 ? 1024 : frames;
        double cursor = sample->cursor;
        sample->stream = reference;
        MacAudio_Mix(expected, count);
        double end = sample->cursor;
        int status = sample->status;

        sample->stream = actual;
        sample->cursor = cursor;
        sample->status = AUDIO_PLAYING;
        /* A control call can spend a long time preparing the next sound.
         * The browser callback must still play the published stream. */
        pthread_mutex_lock(&audio_mutex);
        Render(NULL, (Uint8 *)output, (int)(count * 2 * sizeof(float)));
        pthread_mutex_unlock(&audio_mutex);
        assert(sample->cursor == end && sample->status == status);
        assert(!actual->failed && actual->end - actual->first <= STREAM_FRAMES);
        assert(!memcmp(expected, output, count * 2 * sizeof(float)));
        frames -= count;
    }
}

int main(int argc, char **argv)
{
    assert(argc == 2 && AIL_startup(0));
    MacAudioSample *sample = AIL_open_stream(AUDIO_DRIVER, argv[1], 0);
    assert(sample && sample->stream->mp3);
    MacAudioStream *stream = sample->stream;
    MacAudioStream ref = {0};
    int rate;
    assert(DecodeMp3(stream->encoded, stream->bytes, &ref.ring, &ref.length, &ref.channels, &rate));
    assert(rate == sample->rate && ref.length == stream->length && ref.channels == stream->channels);
    ref.end = UINT64_MAX;
    pthread_cond_init(&ref.wake, NULL);
    AIL_set_stream_reverb_levels(sample, 1, 0);
    AIL_set_stream_loop_count(sample, 1);
    AIL_pause_stream(sample, 0);
    CompareMix(sample, &ref, (ref.length * (uint64_t)driver_rate + rate - 1) / rate + 1);
    assert(sample->status == AUDIO_DONE);

    AIL_set_stream_loop_count(sample, 0);
    int end = (int)(ref.length * 1000ull / rate);
    int positions[] = {0, end / 2, 137, end - 25};
    int rates[] = {rate, rate * 3 / 2, rate * 4 / 5, rate * 2};
    for (size_t r = 0; r < sizeof(rates) / sizeof(*rates); ++r) {
        AIL_set_stream_playback_rate(sample, rates[r]);
        for (size_t i = 0; i < sizeof(positions) / sizeof(*positions); ++i) {
            AIL_set_stream_ms_position(sample, positions[i]);
            /* A native worker begins decoding at the requested position.
             * Downsampling must not include earlier PCM, even on a warm seek. */
            ref.first = (uint64_t)sample->cursor;
            AIL_pause_stream(sample, 0);
            CompareMix(sample, &ref, STREAM_FRAMES * 2);
            assert(sample->status == AUDIO_PLAYING);
        }
    }

    MacAudioStats stats;
    MacAudio_GetStats(&stats);
    assert(stats.callbacks && stats.audible_frames && !stats.lock_misses);
    printf("Browser callbacks under control lock: %llu, missed: %llu\n",
           (unsigned long long)stats.callbacks, (unsigned long long)stats.lock_misses);
    pthread_cond_destroy(&ref.wake);
    free(ref.ring);
    AIL_close_stream(sample);
    AIL_shutdown();
    puts("PASS music stream, seeks, loops and playback rates");
    return 0;
}
