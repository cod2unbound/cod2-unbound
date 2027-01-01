/* Keep the device boundary local to the opt-in client. The ordinary
   driver and the offline check share decoding, mixing and gain. */
#define AIL_open_digital_driver SpOpenHardware
#define AIL_load_sample_buffer SpLoadBuffer
#include "platform/macos_audio.c"
#undef AIL_open_digital_driver
#undef AIL_load_sample_buffer
#include <SDL_timer.h>

static int offline, opened, seededDrive;
static uint64_t submitted;
static void *film;

void AIL_load_sample_buffer(void *handle, int index, const void *data, int size)
{
    SpLoadBuffer(handle,index,data,size);
    if (!offline || index < 0 || index > 1 || size <= 0) return;
    MacAudioSample *s = FindSample(handle);
    if (s && s->buffered) {
        submitted += s->frames[index];
        film = handle;
    }
}

void SpCheckAudio(int measure, int mixDrive)
{
    offline = measure || mixDrive;
    seededDrive = mixDrive;
}

int SpSeededDrive(void) { return seededDrive; }

void *AIL_open_digital_driver(int frequency, int bits, int channels, int flags)
{
    if (!offline) return SpOpenHardware(frequency,bits,channels,flags);
    if (opened) return AUDIO_DRIVER;
    if (frequency < 1000 || frequency > 48000 || channels < 1 || channels > 2)
        return NULL;
    driver_rate = frequency;
    driver_channels = channels;
    ConfigureReverb(0);
    opened = 1;
    fprintf(stderr,"Offline mixer %d Hz, %d channels\n",frequency,channels);
    return AUDIO_DRIVER;
}

/* A seeded check can run ahead of the decoder. StreamFrame stops advancing
   on an empty ring, so let each worker prepare this interval plus the next
   interpolation sample before mixing. Do not hold either lock while waiting. */
static int StreamsReady(size_t frames)
{
    int ready = 1;
    LockAudio();
    for (unsigned i = 0; i < AUDIO_SAMPLES; ++i) {
        const MacAudioSample *s = &samples[i];
        MacAudioStream *stream = s->stream;
        if (!s->allocated || s->status != AUDIO_PLAYING || !stream ||
            !stream->started || stream->failed) continue;
        uint64_t end = (uint64_t)(s->cursor + (double)(frames-1)*s->rate/driver_rate) + 2;
        uint64_t limit = (uint64_t)stream->length * s->loops;
        if (s->loops && end > limit) end = limit;
        if (stream->end < end) {
            ready = 0;
            pthread_cond_signal(&stream->wake);
        }
    }
    UnlockAudio();
    return ready;
}

/* Retain the output envelope and exact sample clock, no sound files. */
int SpMixInterval(unsigned tick, unsigned ms)
{
    if (!offline || !opened || !tick || ms > 50) return 0;
    uint64_t end = (uint64_t)tick*ms*driver_rate/1000;
    size_t frames = end - (uint64_t)(tick-1)*ms*driver_rate/1000;
    float pcm[2400*2];
    if (seededDrive && frames) {
        Uint32 start = SDL_GetTicks();
        while (!StreamsReady(frames)) {
            if (SDL_GetTicks()-start >= 2000) {
                fprintf(stderr,"Campaign stream timed out at tick %u\n",tick);
                return 0;
            }
            usleep(100);
        }
    }
    MacAudio_Mix(pcm,frames);
    /* Queued buffers are not yet audible. Count only the source frames
       which passed the playback cursor, including silent samples. */
    MacAudioSample *s = film ? FindSample(film) : NULL;
    if (s && s->buffered && s->rate > 0) {
        double consumed = (double)submitted - s->frames[0] - s->frames[1] + s->cursor;
        fprintf(stderr,"Audio %u played %.2f ms\n",tick,1000*consumed/s->rate);
    }
    float peak = 0;
    for (size_t i = 0; i < frames*2; ++i) {
        if (!isfinite(pcm[i])) return 0;
        peak = fmaxf(peak,fabsf(pcm[i]));
    }
    fprintf(stderr,"Mix %u frames %llu peak %.6f\n",tick,(unsigned long long)end,peak);
    return 1;
}
