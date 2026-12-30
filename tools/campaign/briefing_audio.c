/* Keep the device boundary local to the opt-in client. The ordinary
   driver and the offline check share decoding, mixing and gain. */
#define AIL_open_digital_driver SpOpenHardware
#define AIL_load_sample_buffer SpLoadBuffer
#include "platform/macos_audio.c"
#undef AIL_open_digital_driver
#undef AIL_load_sample_buffer

static int offline, opened;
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

void SpCheckAudio(int enable)
{
    offline = enable;
}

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

/* Retain the output envelope and exact sample clock, no sound files. */
int SpMixInterval(unsigned tick, unsigned ms)
{
    if (!offline || !opened || !tick || ms > 50) return 0;
    uint64_t end = (uint64_t)tick*ms*driver_rate/1000;
    size_t frames = end - (uint64_t)(tick-1)*ms*driver_rate/1000;
    float pcm[2400*2];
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
