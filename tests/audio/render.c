/* Keep SDK types separate from the reconstructed engine declarations. */
#include "platform/macos_audio.c"

int AudioOutput_Render(float *pcm, unsigned int frames, int *silent)
{
    AudioUnitRenderActionFlags flags = 0;
    AudioBufferList buffers = {.mNumberBuffers = 1};
    buffers.mBuffers[0].mNumberChannels = 2;
    buffers.mBuffers[0].mDataByteSize = frames * 2 * sizeof(float);
    buffers.mBuffers[0].mData = pcm;
    OSStatus result = Render(NULL, &flags, NULL, 0, frames, &buffers);
    *silent = (flags & kAudioUnitRenderAction_OutputIsSilence) != 0;
    return result;
}

/* The callback and reporter share these tests without opening a device. */
void AudioOutput_Report(const char *reason, void (*print)(const char *, ...))
{
    LogOutputStats(reason, print);
}

void AudioOutput_RecordDropout(unsigned int frames)
{
    RecordOutputStats(frames, 0, 1, 0, 0);
}

int AudioOutput_RenderLoud(void)
{
    int16_t source[] = {24576, 24576, 24576, 24576, 24576, 24576, 24576, 24576};
    void *sample = AIL_allocate_sample_handle(AUDIO_DRIVER);
    if (!sample)
        return 0;
    AIL_set_sample_type(sample, 1, 0);
    AIL_set_sample_address(sample, source, sizeof(source));
    AIL_set_sample_volume_levels(sample, 2, 2);
    AIL_resume_sample(sample);
    int silent;
    float mixed[16];
    int valid = !AudioOutput_Render(mixed, 8, &silent) && !silent;
    for (size_t i = 0; i < sizeof(mixed) / sizeof(*mixed); ++i)
        valid &= mixed[i] == 1;
    AIL_release_sample_handle(sample);
    return valid;
}

enum { CONTENTION_BUFFERS = 8, CONTENTION_FRAMES = 16 };

typedef struct {
    pthread_mutex_t mutex;
    pthread_cond_t done;
    int completed;
    int silent;
    float pcm[CONTENTION_BUFFERS][CONTENTION_FRAMES * 2];
} ContentionOutput;

static void *RenderDuringContention(void *context)
{
    ContentionOutput *output = context;
    for (int i = 0; i < CONTENTION_BUFFERS; ++i) {
        int silent;
        usleep(10000);
        if (AudioOutput_Render(output->pcm[i], CONTENTION_FRAMES, &silent) || silent)
            ++output->silent;
    }
    pthread_mutex_lock(&output->mutex);
    output->completed = 1;
    pthread_cond_signal(&output->done);
    pthread_mutex_unlock(&output->mutex);
    return NULL;
}

int AudioOutput_CheckContention(void)
{
    int16_t source[(CONTENTION_BUFFERS + 2) * CONTENTION_FRAMES];
    for (size_t i = 0; i < sizeof(source) / sizeof(*source); ++i)
        source[i] = 1000 + (int)i;
    void *sample = AIL_allocate_sample_handle(AUDIO_DRIVER);
    if (!sample)
        return 0;
    AIL_set_sample_type(sample, 1, 0);
    AIL_set_sample_address(sample, source, sizeof(source));
    AIL_resume_sample(sample);

    float first[CONTENTION_FRAMES * 2] = {0}, last[CONTENTION_FRAMES * 2] = {0};
    int silent;
    int valid = !AudioOutput_Render(first, CONTENTION_FRAMES, &silent) && !silent;
    ContentionOutput output = {
        .mutex = PTHREAD_MUTEX_INITIALIZER, .done = PTHREAD_COND_INITIALIZER
    };
    MacAudioStats before, after;
    MacAudio_GetStats(&before);
    pthread_mutex_lock(&audio_mutex);
    pthread_t thread;
    int started = !pthread_create(&thread, NULL, RenderDuringContention, &output);
    pthread_mutex_lock(&output.mutex);
    struct timespec limit;
    clock_gettime(CLOCK_REALTIME, &limit);
    limit.tv_sec += 2;
    while (started && !output.completed &&
           !pthread_cond_timedwait(&output.done, &output.mutex, &limit)) {}
    int completed_while_locked = output.completed;
    pthread_mutex_unlock(&output.mutex);
    pthread_mutex_unlock(&audio_mutex);
    if (started)
        pthread_join(thread, NULL);
    pthread_mutex_destroy(&output.mutex);
    pthread_cond_destroy(&output.done);
    MacAudio_GetStats(&after);
    valid &= !AudioOutput_Render(last, CONTENTION_FRAMES, &silent) && !silent;

    size_t differences = 0;
    for (size_t i = 0; i < sizeof(source) / sizeof(*source); ++i) {
        size_t block = i / CONTENTION_FRAMES;
        const float *pcm = block == 0 ? first :
            (block == CONTENTION_BUFFERS + 1 ? last : output.pcm[block - 1]);
        size_t at = i % CONTENTION_FRAMES * 2;
        float expected = source[i] / 32768.0f;
        differences += pcm[at] != expected || pcm[at + 1] != expected;
    }
    uint64_t misses = after.lock_misses - before.lock_misses;
    fprintf(stderr, "Audio contention: completed_while_locked=%d silent_buffers=%d lock_misses=%llu "
            "discontinuous_frames=%zu\n", completed_while_locked, output.silent,
            (unsigned long long)misses, differences);
    AIL_release_sample_handle(sample);
    return valid && completed_while_locked && !output.silent && !misses && !differences;
}
