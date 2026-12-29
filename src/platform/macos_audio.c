#include "macos_audio.h"

#if (defined(__APPLE__) && defined(COD2_X64)) || COD2_WINDOWS_NATIVE || COD2_LINUX_CLIENT || COD2_HOSTED
#if defined(__APPLE__)
#include <AudioToolbox/AudioToolbox.h>
#include <CoreAudio/CoreAudio.h>
#else
/* Windows has the same mixer. SDL plays it and reads WAV; minimp3 reads MP3. */
#if COD2_HOSTED
#include "macos_audio/01.inc"
#else
#include <SDL.h>
#endif
#define MINIMP3_IMPLEMENTATION
#define MINIMP3_FLOAT_OUTPUT
#define MINIMP3_ONLY_MP3
#include "third_party/minimp3/minimp3.h"
typedef int OSStatus;
typedef unsigned int UInt32;
enum {
    noErr = 0,
    kAudio_ParamError = -50,
    kAudioFileUnsupportedDataFormatError = 1,
    kAudioFileUnsupportedFileTypeError = 2,
    kAudioFileFileNotFoundError = 3
};
#endif
#include <errno.h>
#include <inttypes.h>
#include <limits.h>
#include <math.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

/* The selected Miles rate is the mix rate. CoreAudio converts that rate to
 * the device format; matching rates leave source samples unchanged. */
#define AUDIO_RATE 44100
#define AUDIO_SAMPLES 256
#define AUDIO_MAX_BYTES (256u * 1024u * 1024u)
#define AUDIO_DRIVER ((void *)(uintptr_t)1)
#define AUDIO_PROVIDER ((void *)(uintptr_t)2)
#define AUDIO_DONE 2
#define AUDIO_PLAYING 4
#define AUDIO_STOPPED 8
#define STREAM_FRAMES 32768
/* A fully decoded host stream uses the whole track as its ring. */
#if COD2_HOSTED
#define STREAM_BUFFER_FRAMES(stream) ((stream)->mp3 ? STREAM_FRAMES : (stream)->length)
/* The browser retains decoded data across seeks. Only history at or
 * after the seek belongs to the new playback interval. */
#define STREAM_HISTORY_START(stream) ((stream)->seekFrame > (stream)->first ? (stream)->seekFrame : (stream)->first)
#else
#define STREAM_HISTORY_START(stream) ((stream)->first)
#define STREAM_BUFFER_FRAMES(stream) STREAM_FRAMES
#endif
#define STREAM_READ_BYTES (64u * 1024u)

typedef struct MacAudioStream MacAudioStream;

typedef struct {
    int allocated, status, format, rate, channels, block_size;
    int stream_rate;
    int spatial, loops, remaining_loops, buffered, active_buffer, prepared;
    uint64_t generation;
    const void *source;
    size_t source_bytes;
    float *pcm[2];
    size_t frames[2];
    double cursor;
    float resample_previous[2];
    float left, right, dry, wet, position[3], min_distance, max_distance;
    MacAudioStream *stream;
} MacAudioSample;

struct MacAudioStream {
    MacAudioSample *sample;
#if defined(__APPLE__)
    AudioFileID file;
    ExtAudioFileRef decoder;
#else
    float *decoded; /* the whole file, decoded when the stream opens */
#endif
#if COD2_HOSTED
    struct CompressedStream *mp3;
    uint64_t seekFrame;
#endif
    FILE *disk;
    unsigned long handle;
    MacAudioCloseCallback close;
    MacAudioSeekCallback seek;
    MacAudioReadCallback read;
    size_t bytes, length;
    unsigned char *encoded;
    size_t encoded_capacity, encoded_first, encoded_count;
    int channels, stop, failed, started;
    uint64_t serial, first, end;
    float *ring;
    pthread_t thread;
    pthread_cond_t wake;
};

static int StreamFrame(MacAudioSample *sample, float *left, float *right);
static void CloseStream(MacAudioSample *sample);

typedef struct {
    const unsigned char *data;
    size_t size;
} MacAudioFile;

/* Control calls hold audio_mutex before taking mix_mutex. Only the latter
 * protects the PCM and cursors shared with the output callback and stream workers.
 * Drop it whenever a control call allocates, decodes, frees or waits. */
static pthread_mutex_t audio_mutex = PTHREAD_MUTEX_INITIALIZER;
static pthread_mutex_t mix_mutex = PTHREAD_MUTEX_INITIALIZER;

static void LockAudio(void)
{
    pthread_mutex_lock(&audio_mutex);
    pthread_mutex_lock(&mix_mutex);
}

static void UnlockAudio(void)
{
    pthread_mutex_unlock(&mix_mutex);
    pthread_mutex_unlock(&audio_mutex);
}

static void FreePCM(float *first, float *second)
{
    if (!first && !second)
        return;
    pthread_mutex_unlock(&mix_mutex);
    free(first);
    free(second);
    pthread_mutex_lock(&mix_mutex);
}

#if defined(__APPLE__)
static AudioUnit output_unit;
#else
static SDL_AudioDeviceID output_device;
#endif
static MacAudioSample samples[AUDIO_SAMPLES];
/* Guarded by mix_mutex and retained across shutdown to reject stale decodes. */
static uint64_t sample_generation;
static int driver_rate = 44100, driver_channels = 2;
static int preferences[64];
static float listener[3], rolloff = 1.0f, distance_factor = 1.0f;
static float master_dry = 1.0f, master_wet = 0.0f;
static char last_error[256];
static MacAudioOpenCallback file_open;
static MacAudioCloseCallback file_close;
static MacAudioSeekCallback file_seek;
static MacAudioReadCallback file_read;
static atomic_uint_fast64_t output_callbacks, output_frames, audible_frames, lock_misses;
static _Atomic(float) output_peak;

/* One serialized output callback writes an interval at a time. The game
 * thread switches intervals and waits for a writer already in flight before
 * reading the retired interval. The callback never waits for the reporter. */
enum { OUTPUT_INTERVAL = 1, OUTPUT_RECORDING = 2 };
static atomic_uint output_interval;
static struct {
    MacAudioStats stats;
    uint64_t miss_run, longest_miss_run;
    float mix_peak;
} output_intervals[2];

/* Measured software-reverb network: four damped combs followed by two
 * allpass stages. Coefficients and single-precision state reproduce the
 * original impulse responses; accumulation uses double precision. */
#define REVERB_LINE_FRAMES 16782 /* longest delay at 384 kHz */
#define REVERB_PRE_FRAMES 115202 /* largest preset predelay at 384 kHz */
typedef struct {
    float line[6][REVERB_LINE_FRAMES], gain[6];
    int length[6], position[6];
    float a, b, c, x1, x2, y1, y2;
    int32_t predelay[REVERB_PRE_FRAMES];
    int pre_position, pre_length;
    uint64_t tail, tail_length;
} MacReverb;
static MacReverb room_reverb;
static const float room_parameters[26][4] = {
    {0,1.493f,.5f,.011f}, {.250f,.1f,0,.002f}, {.417f,.4f,.666f,.003f},
    {.750f,1.499f,.166f,.011f}, {.208f,.478f,0,.004f}, {.300f,2.309f,.680f,.017f},
    {.403f,4.279f,.5f,.030f}, {.500f,3.961f,.5f,.029f}, {.500f,2.886f,1.304f,.022f},
    {.361f,7.284f,.332f,.030f}, {.500f,10,.300f,.030f}, {.153f,.259f,.550f,.030f},
    {.361f,1.493f,.5f,.011f}, {.444f,2.697f,.638f,.020f}, {.250f,1.752f,.776f,.011f},
    {.111f,3.145f,.472f,.088f}, {.111f,2.767f,.224f,.011f}, {.200f,.8f,.2f,.300f},
    {.550f,3,.550f,.043f}, {.120f,.8f,.180f,.100f}, {.208f,1.652f,1.5f,.012f},
    {.652f,2.886f,.250f,.021f}, {1,1.499f,.1f,.011f}, {.875f,8.392f,1.388f,.011f},
    {.139f,10,1.5f,.011f}, {.486f,7.563f,4,.011f}
};

static void ConfigureReverb(int room)
{
    static const float delay[] = {.0297f,.0371f,.0411f,.0437f,.005f,.0017f};
    MacReverb *r = &room_reverb;
    const float *p = room_parameters[room];
    float reciprocal_time = 1.0f / p[1];
    for (int i = 0; i < 6; ++i) {
        r->length[i] = (int)lrint((double)delay[i] * driver_rate);
        if (r->position[i] >= r->length[i]) r->position[i] = 0;
    }
    for (int i = 0; i < 4; ++i)
        r->gain[i] = pow((double).001f, (double)delay[i] * reciprocal_time);
    r->gain[4] = pow((double).001f, (double).005f / .09685350209474564f);
    r->gain[5] = pow((double).001f, (double).0017f / .032924000173807144f);
    double cotangent = 1.0 / tan((double)p[2] * .39269909262657166f);
    double a = 1.0 / (1.0 + sqrt(2.0) * cotangent + cotangent * cotangent);
    r->a = a;
    r->b = 2.0 * (1.0 - cotangent * cotangent) * a;
    r->c = (1.0 - sqrt(2.0) * cotangent + cotangent * cotangent) * a;
    r->pre_length = (int)lrint((double)p[3] * driver_rate);
    r->tail_length = (uint64_t)ceil(((double)p[1] + p[3] + .1) * driver_rate);
}

/* The original conversion rounds to a 64-bit integer and retains its low
 * 32 bits. Its indefinite value has zero low bits, including NaN/overflow
 * from the zero-damping and maximum-damping presets. Avoid undefined casts. */
static int32_t ReverbInteger(double value)
{
    if (!isfinite(value) || value >= 0x1p63 || value < -0x1p63) return 0;
    uint32_t low = (uint32_t)(uint64_t)llrint(value);
    int32_t result;
    memcpy(&result, &low, sizeof(result));
    return result;
}

static void ReverbFrame(int32_t input, int32_t output[2])
{
    MacReverb *r = &room_reverb;
    int write = (r->pre_position + r->pre_length) % REVERB_PRE_FRAMES;
    r->predelay[write] = (int32_t)((uint32_t)r->predelay[write] + (uint32_t)input);
    int32_t delayed = r->predelay[r->pre_position];
    r->predelay[r->pre_position] = 0;
    r->pre_position = (r->pre_position + 1) % REVERB_PRE_FRAMES;
    double x = (double)delayed * r->a;
    double y = x + 2.0 * r->x1 + r->x2 - (double)r->b * r->y1 - (double)r->c * r->y2;
    r->x2 = r->x1; r->x1 = x;
    r->y2 = r->y1; r->y1 = y + (double)1.0e-10f;
    float sum = (double)r->line[1][r->position[1]] + r->line[0][r->position[0]]
        + r->line[3][r->position[3]] + r->line[2][r->position[2]];
    for (int i = 0; i < 4; ++i)
        r->line[i][r->position[i]] = (double)r->gain[i] * r->line[i][r->position[i]] + y;
    double old_first = r->line[4][r->position[4]];
    double new_first = sum + (double)r->gain[4] * old_first;
    r->line[4][r->position[4]] = new_first;
    float first = old_first - (double)r->gain[4] * new_first;
    double old_second = r->line[5][r->position[5]];
    float feedback = (double)r->gain[5] * old_second;
    double new_second = (double)first * .25f + feedback;
    r->line[5][r->position[5]] = new_second;
    output[0] = ReverbInteger(old_second - (double)r->gain[5] * new_second);
    output[1] = ReverbInteger(old_second - (double)r->gain[5] * ((double)first * .15f + feedback));
    for (int i = 0; i < 6; ++i)
        if (++r->position[i] == r->length[i]) r->position[i] = 0;
}

static float ReverbVolume(float left, float right)
{
    if (left <= 0) return right;
    if (right <= 0) return left;
    double ratio = pow((double)right / left, 10.0 / 3.0);
    double pan = ratio / (1.0 + ratio);
    return right / pow(pan, .3);
}

static int AudioError(const char *operation, OSStatus error)
{
    snprintf(last_error, sizeof(last_error), "%s: OSStatus %d", operation, (int)error);
    return 0;
}

static float Clamp(float value, float min, float max)
{
    return isfinite(value) ? fmaxf(min, fminf(max, value)) : min;
}

static unsigned int Read16(const unsigned char *p)
{
    return (unsigned int)p[0] | ((unsigned int)p[1] << 8);
}

static unsigned int Read32(const unsigned char *p)
{
    return (unsigned int)p[0] | ((unsigned int)p[1] << 8) | ((unsigned int)p[2] << 16) | ((unsigned int)p[3] << 24);
}

static void Write16(unsigned char *p, unsigned int value)
{
    p[0] = (unsigned char)value;
    p[1] = (unsigned char)(value >> 8);
}

static void Write32(unsigned char *p, unsigned int value)
{
    Write16(p, value);
    Write16(p + 2, value >> 16);
}

static MacAudioSample *FindSample(void *handle)
{
    uintptr_t offset = (uintptr_t)handle - (uintptr_t)samples;
    if (offset >= sizeof(samples) || offset % sizeof(*samples))
        return NULL;
    MacAudioSample *sample = &samples[offset / sizeof(*samples)];
    return sample->allocated ? sample : NULL;
}

static void ResetSample(MacAudioSample *sample)
{
    int spatial = sample->spatial;
    float *first = sample->pcm[0], *second = sample->pcm[1];
    memset(sample, 0, sizeof(*sample));
    sample->generation = ++sample_generation;
    sample->allocated = 1;
    sample->spatial = spatial;
    sample->status = AUDIO_DONE;
    sample->rate = driver_rate;
    sample->channels = 1;
    sample->left = sample->right = sample->dry = 1.0f;
    sample->loops = sample->remaining_loops = 1;
    sample->min_distance = 1.0f;
    sample->max_distance = 100000.0f;
    FreePCM(first, second);
}

#if defined(__APPLE__)
static OSStatus FileRead(void *client, SInt64 position, UInt32 count, void *buffer, UInt32 *actual)
{
    MacAudioFile *file = client;
    *actual = 0;
    if (position < 0 || (uint64_t)position > file->size)
        return kAudioFilePositionError;
    size_t available = file->size - (size_t)position;
    if (count > available)
        count = (UInt32)available;
    memcpy(buffer, file->data + (size_t)position, count);
    *actual = count;
    return noErr;
}

static SInt64 FileSize(void *client)
{
    return (SInt64)((MacAudioFile *)client)->size;
}

static int DecodeFile(const void *data, size_t size, float **pcm, size_t *frames, int *channels, int *rate)
{
    AudioFileID file = NULL;
    ExtAudioFileRef decoder = NULL;
    MacAudioFile memory = { data, size };
    OSStatus error = AudioFileOpenWithCallbacks(&memory, FileRead, NULL, FileSize, NULL, 0, &file);
    if (error)
        return AudioError("AudioFileOpenWithCallbacks", error);
    error = ExtAudioFileWrapAudioFileID(file, false, &decoder);
    if (error) {
        AudioFileClose(file);
        return AudioError("ExtAudioFileWrapAudioFileID", error);
    }
    AudioStreamBasicDescription input = { 0 };
    UInt32 property_size = sizeof(input);
    error = ExtAudioFileGetProperty(decoder, kExtAudioFileProperty_FileDataFormat, &property_size, &input);
    if (!error && (input.mChannelsPerFrame < 1 || input.mChannelsPerFrame > 2 || input.mSampleRate < 1000 || input.mSampleRate > 384000))
        error = kAudio_ParamError;
    AudioStreamBasicDescription output = {
        .mSampleRate = input.mSampleRate,
        .mFormatID = kAudioFormatLinearPCM,
        .mFormatFlags = kAudioFormatFlagsNativeFloatPacked,
        .mBytesPerPacket = input.mChannelsPerFrame * sizeof(float),
        .mFramesPerPacket = 1,
        .mBytesPerFrame = input.mChannelsPerFrame * sizeof(float),
        .mChannelsPerFrame = input.mChannelsPerFrame,
        .mBitsPerChannel = 32
    };
    if (!error)
        error = ExtAudioFileSetProperty(decoder, kExtAudioFileProperty_ClientDataFormat, sizeof(output), &output);
    SInt64 length = 0;
    property_size = sizeof(length);
    if (!error)
        error = ExtAudioFileGetProperty(decoder, kExtAudioFileProperty_FileLengthFrames, &property_size, &length);
    if (!error && (length < 0 || (uint64_t)length > AUDIO_MAX_BYTES / output.mBytesPerFrame))
        error = kAudio_ParamError;
    size_t capacity = length > 0 ? (size_t)length : 4096;
    float *result = !error ? malloc(capacity * output.mBytesPerFrame) : NULL;
    if (!error && !result)
        error = -ENOMEM;
    size_t used = 0;
    while (!error) {
        if (used == capacity) {
            if (capacity >= AUDIO_MAX_BYTES / output.mBytesPerFrame) {
                error = -ENOMEM;
                break;
            }
            size_t new_capacity = capacity * 2;
            if (new_capacity > AUDIO_MAX_BYTES / output.mBytesPerFrame)
                new_capacity = AUDIO_MAX_BYTES / output.mBytesPerFrame;
            float *resized = realloc(result, new_capacity * output.mBytesPerFrame);
            if (!resized) {
                error = -ENOMEM;
                break;
            }
            result = resized;
            capacity = new_capacity;
        }
        UInt32 read_frames = (UInt32)fmin((double)(capacity - used), 4096.0);
        AudioBufferList buffers = { .mNumberBuffers = 1, .mBuffers = {{ output.mChannelsPerFrame, read_frames * output.mBytesPerFrame, result + used * output.mChannelsPerFrame }} };
        error = ExtAudioFileRead(decoder, &read_frames, &buffers);
        used += read_frames;
        if (!read_frames)
            break;
    }
    ExtAudioFileDispose(decoder);
    AudioFileClose(file);
    if (error) {
        free(result);
        return AudioError("ExtAudioFile decode", error);
    }
    *pcm = result;
    *frames = used;
    *channels = (int)output.mChannelsPerFrame;
    *rate = (int)output.mSampleRate;
    return 1;
}
#else
static int DecodeWave(const void *data, size_t size, float **pcm, size_t *frames, int *channels, int *rate)
{
    SDL_AudioSpec spec;
    Uint8 *wave;
    Uint32 bytes;
    if (size > AUDIO_MAX_BYTES || !SDL_LoadWAV_RW(SDL_RWFromConstMem(data, (int)size), 1, &spec, &wave, &bytes)) {
        snprintf(last_error, sizeof(last_error), "SDL_LoadWAV: %s", SDL_GetError());
        return 0;
    }
    SDL_AudioCVT convert;
    int error = spec.channels < 1 || spec.channels > 2
        || SDL_BuildAudioCVT(&convert, spec.format, spec.channels, spec.freq, AUDIO_F32SYS, spec.channels, spec.freq) < 0;
    if (!error) {
        convert.len = (int)bytes;
        convert.buf = malloc(bytes ? (size_t)bytes * convert.len_mult : 1);
        error = !convert.buf;
    }
    if (!error) {
        memcpy(convert.buf, wave, bytes);
        error = bytes && SDL_ConvertAudio(&convert) < 0;
        if (error)
            free(convert.buf);
    }
    SDL_FreeWAV(wave);
    if (error)
        return AudioError("WAV conversion", kAudioFileUnsupportedDataFormatError);
    *pcm = (float *)convert.buf;
    *frames = bytes ? (size_t)convert.len_cvt / (spec.channels * sizeof(float)) : 0;
    *channels = spec.channels;
    *rate = spec.freq;
    return 1;
}

static int DecodeMp3(const unsigned char *data, size_t size, float **pcm, size_t *frames, int *channels, int *rate)
{
    mp3dec_t decoder;
    float frame[MINIMP3_MAX_SAMPLES_PER_FRAME];
    float *result = NULL;
    size_t used = 0, capacity = 0;
    int out_channels = 0, out_rate = 0;
    /* minimp3 trusts a frame once later frames agree with it, and a trailing ID3v1 tag
       stops that check on a short file such as ambient/silentsong.mp3. */
    if (size >= 128 && !memcmp(data + size - 128, "TAG", 3))
        size -= 128;
    mp3dec_init(&decoder);
    while (size) {
        mp3dec_frame_info_t info;
        int count = mp3dec_decode_frame(&decoder, data, size > INT_MAX ? INT_MAX : (int)size, frame, &info);
        if (!info.frame_bytes)
            break;
        data += info.frame_bytes;
        size -= (size_t)info.frame_bytes;
        if (!count)
            continue;
        if (!out_channels) {
            out_channels = info.channels;
            out_rate = info.hz;
        }
        if (info.channels != out_channels || info.hz != out_rate)
            continue;
        if (used + (size_t)count > capacity) {
            size_t new_capacity = capacity ? capacity * 2 : 65536;
            float *resized = new_capacity <= AUDIO_MAX_BYTES / sizeof(float) / (size_t)out_channels
                ? realloc(result, new_capacity * (size_t)out_channels * sizeof(float)) : NULL;
            if (!resized) {
                free(result);
                return AudioError("MP3 allocation", -ENOMEM);
            }
            result = resized;
            capacity = new_capacity;
        }
        memcpy(result + used * (size_t)out_channels, frame, (size_t)count * (size_t)out_channels * sizeof(float));
        used += (size_t)count;
    }
    if (!used || out_channels < 1 || out_channels > 2) {
        free(result);
        return AudioError("Unsupported or empty MP3", kAudioFileUnsupportedDataFormatError);
    }
    *pcm = result;
    *frames = used;
    *channels = out_channels;
    *rate = out_rate;
    return 1;
}

static int DecodeFile(const void *data, size_t size, float **pcm, size_t *frames, int *channels, int *rate)
{
    if (size >= 12 && !memcmp(data, "RIFF", 4) && !memcmp((const char *)data + 8, "WAVE", 4))
        return DecodeWave(data, size, pcm, frames, channels, rate);
    return DecodeMp3(data, size, pcm, frames, channels, rate);
}
#endif

static int DecodeInfo(const MacAudioSoundInfo *info, float **pcm, size_t *frames, int *channels, int *rate)
{
    if (!info || !info->data_ptr || info->data_len > AUDIO_MAX_BYTES || info->channels < 1 || info->channels > 2 || info->rate < 1000 || info->rate > 384000)
        return AudioError("Invalid sample metadata", kAudio_ParamError);
    if (info->format != 1 && info->format != 3 && info->format != 0x11)
        return AudioError("Unsupported WAV format", kAudioFileUnsupportedDataFormatError);
    if ((info->format == 1 && info->bits != 8 && info->bits != 16 && info->bits != 24 && info->bits != 32) || (info->format == 3 && info->bits != 32))
        return AudioError("Unsupported PCM bit depth", kAudioFileUnsupportedDataFormatError);
    if (info->format != 0x11) {
        size_t bytes_per_sample = (size_t)info->bits / 8;
        size_t alignment = (size_t)info->channels * bytes_per_sample;
        size_t frame_count = info->data_len / alignment;
        if (info->data_len % alignment || frame_count > AUDIO_MAX_BYTES / sizeof(float) / info->channels)
            return AudioError("Invalid PCM sample size", kAudio_ParamError);
        float *result = malloc((frame_count ? frame_count : 1) * info->channels * sizeof(float));
        if (!result)
            return AudioError("PCM allocation", -ENOMEM);
        const unsigned char *source = info->data_ptr;
        for (size_t i = 0; i < frame_count * info->channels; ++i) {
            const unsigned char *value = source + i * bytes_per_sample;
            if (info->format == 3) {
                uint32_t bits = Read32(value);
                memcpy(&result[i], &bits, sizeof(float));
                result[i] = Clamp(result[i], -1, 1);
            } else if (info->bits == 8) {
                result[i] = ((int)value[0] - 128) / 128.0f;
            } else if (info->bits == 16) {
                result[i] = (int16_t)Read16(value) / 32768.0f;
            } else if (info->bits == 24) {
                int32_t sample = (int32_t)((uint32_t)value[0] | ((uint32_t)value[1] << 8) | ((uint32_t)value[2] << 16));
                if (sample & 0x800000)
                    sample |= (int32_t)0xff000000;
                result[i] = sample / 8388608.0f;
            } else {
                result[i] = (int32_t)Read32(value) / 2147483648.0f;
            }
        }
        *pcm = result;
        *frames = frame_count;
        *channels = (int)info->channels;
        *rate = (int)info->rate;
        return 1;
    }
    size_t header_size = info->format == 0x11 ? 60 : 44;
    size_t wave_size = header_size + info->data_len + (info->data_len & 1);
    unsigned char *wave = calloc(1, wave_size);
    if (!wave)
        return AudioError("WAV allocation", -ENOMEM);
    memcpy(wave, "RIFF", 4);
    Write32(wave + 4, (unsigned int)(wave_size - 8));
    memcpy(wave + 8, "WAVEfmt ", 8);
    Write32(wave + 16, info->format == 0x11 ? 20 : 16);
    Write16(wave + 20, (unsigned int)info->format);
    Write16(wave + 22, (unsigned int)info->channels);
    Write32(wave + 24, (unsigned int)info->rate);
    unsigned int alignment = (unsigned int)(info->channels * info->bits / 8);
    unsigned int samples_per_block = 1;
    if (info->format == 0x11) {
        alignment = (unsigned int)info->block_size;
        if (alignment < (unsigned int)info->channels * 4 || alignment > 65535) {
            free(wave);
            return AudioError("Invalid IMA ADPCM block size", kAudio_ParamError);
        }
        samples_per_block = (alignment - 4 * (unsigned int)info->channels) * 2 / (unsigned int)info->channels + 1;
        Write16(wave + 36, 2);
        Write16(wave + 38, samples_per_block);
        memcpy(wave + 40, "fact", 4);
        Write32(wave + 44, 4);
        Write32(wave + 48, (unsigned int)(info->samples ? info->samples : info->data_len / alignment * samples_per_block));
    }
    Write32(wave + 28, (unsigned int)(info->rate * alignment / samples_per_block));
    Write16(wave + 32, alignment);
    Write16(wave + 34, (unsigned int)info->bits);
    memcpy(wave + header_size - 8, "data", 4);
    Write32(wave + header_size - 4, (unsigned int)info->data_len);
    memcpy(wave + header_size, info->data_ptr, info->data_len);
    int result = DecodeFile(wave, wave_size, pcm, frames, channels, rate);
    free(wave);
    return result;
}

static MacAudioSoundInfo SampleInfo(MacAudioSample *sample, const void *data, size_t bytes)
{
    int channels = (sample->format & 2) ? 2 : 1;
    int bits = (sample->format & 8) ? 32 : ((sample->format & 1) ? 16 : 8);
    MacAudioSoundInfo info = {
        .format = (sample->format & 4) ? 0x11 : 1,
        .data_ptr = data, .data_len = bytes, .rate = (unsigned long)sample->rate,
        .bits = (sample->format & 4) ? 4 : bits, .channels = channels,
        .block_size = (unsigned long)sample->block_size, .initial_ptr = data
    };
    return info;
}

static void PrepareSample(MacAudioSample *sample)
{
    if (sample->prepared || sample->buffered || !sample->source_bytes)
        return;
    MacAudioSoundInfo info = SampleInfo(sample, sample->source, sample->source_bytes);
    float *old = sample->pcm[0], *pcm = NULL;
    size_t frames = 0;
    int channels, rate;
    pthread_mutex_unlock(&mix_mutex);
    int prepared = DecodeInfo(&info, &pcm, &frames, &channels, &rate);
    pthread_mutex_lock(&mix_mutex);
    sample->pcm[0] = pcm;
    sample->frames[0] = frames;
    if (prepared)
        sample->channels = channels;
    sample->prepared = prepared;
    FreePCM(old, NULL);
}

/* Miles integrates the source interval when reducing the rate. The first
 * interval starts with a zero history sample; subsequent intervals retain the
 * preceding sample across buffer/loop boundaries. Fractional PCM contributions
 * are truncated before accumulation, as measured at 3:2 and 5:2 rates. */
static int DownsampleFrame(MacAudioSample *sample, double step, float *left, float *right)
{
    double start = sample->cursor, end = start + step;
    double sum[2] = {0, 0};
    int index = sample->active_buffer;
    size_t length = sample->frames[index];
    double limit = sample->stream ? (double)sample->stream->length * sample->loops : (double)length * sample->remaining_loops;
    int finite = sample->loops && !sample->buffered;
    if (finite && end - 1 >= limit) {
        sample->status = AUDIO_DONE;
        return 0;
    }
    for (double position = floor(start); position < end; position += 1) {
        double weight = fmin(end, position + 1) - fmax(start, position);
        float value[2] = {0, 0};
        int64_t frame = (int64_t)position - 1;
        if (sample->stream) {
            MacAudioStream *stream = sample->stream;
            uint64_t limit = sample->loops ? (uint64_t)stream->length * sample->loops : UINT64_MAX;
            if (frame >= 0 && (uint64_t)frame >= STREAM_HISTORY_START(stream) && (uint64_t)frame < limit) {
                if ((uint64_t)frame >= stream->end) return 0;
                size_t at = ((uint64_t)frame % STREAM_BUFFER_FRAMES(stream)) * stream->channels;
                value[0] = stream->ring[at];
                value[1] = stream->channels == 2 ? stream->ring[at + 1] : value[0];
            }
        } else if (frame < 0) {
            value[0] = sample->resample_previous[0];
            value[1] = sample->resample_previous[1];
        } else {
            const float *pcm = sample->pcm[index];
            size_t at = (size_t)frame;
            if (at >= length) {
                if (sample->buffered) {
                    at -= length;
                    pcm = sample->pcm[1 - index];
                    if (at >= sample->frames[1 - index]) pcm = NULL;
                } else if (!sample->loops || sample->remaining_loops > 1) {
                    at %= length;
                } else {
                    pcm = NULL;
                }
            }
            if (pcm) {
                value[0] = pcm[at * sample->channels];
                value[1] = sample->channels == 2 ? pcm[at * 2 + 1] : value[0];
            }
        }
        sum[0] += floor((double)value[0] * 32768 * weight);
        sum[1] += floor((double)value[1] * 32768 * weight);
    }
    *left = sum[0] / 32768;
    *right = sum[1] / 32768;
    return 1;
}

static void MixLocked(float *stereo, size_t frame_count, int output_channels, float *mix_peak)
{
    memset(stereo, 0, frame_count * output_channels * sizeof(float));
    int32_t wet_buffer[1024];
    unsigned char wet_active[1024];
    for (size_t chunk = 0; chunk < frame_count; chunk += 1024) {
        size_t count = frame_count - chunk;
        if (count > 1024)
            count = 1024;
        memset(wet_buffer, 0, count * sizeof(*wet_buffer));
        memset(wet_active, 0, count);
        for (int n = 0; n < AUDIO_SAMPLES; ++n) {
            MacAudioSample *sample = &samples[n];
            if (!sample->allocated || sample->status != AUDIO_PLAYING)
                continue;
            float left = sample->left, right = sample->right;
            if (sample->spatial) {
                float x = sample->position[0] - listener[0];
                float y = sample->position[1] - listener[1];
                float z = sample->position[2] - listener[2];
                float distance = sqrtf(x * x + y * y + z * z);
                /* Windows 1.3 plays 3D sounds through Miles' "Fast 2D Positional
                 * Audio" provider. Measured there: the pan is linear in the angle
                 * off the median plane (not a constant-power curve), elevation only
                 * counts through that angle, and a source behind the ear line plays
                 * at three quarters, as a step. position[] is right, up, forward. */
                float lateral = distance > 0 ? Clamp(x / distance, -1, 1) : 0;
                float pan = asinf(lateral) * (float)(2.0 / M_PI);
                float rear = z < 0 ? 0.75f : 1.0f;
                float attenuation = 1.0f;
                if (rolloff > 0 && distance * distance_factor > sample->min_distance) {
                    float range = fmaxf(sample->max_distance - sample->min_distance, 1);
                    attenuation = powf(Clamp(1 - (distance * distance_factor - sample->min_distance) / range, 0, 1), rolloff);
                }
                left *= (1 - pan) * 0.5f * rear * attenuation;
                right *= (1 + pan) * 0.5f * rear * attenuation;
            }
            /* Miles rounds the composed dry channel gain to 1/2048 before
             * applying it to source PCM. Keep this after spatial attenuation. */
            float dry_left = (float)lrintf(left * sample->dry * master_dry * 2048.0f) / 2048.0f;
            float dry_right = (float)lrintf(right * sample->dry * master_dry * 2048.0f) / 2048.0f;
            double step = (double)sample->rate / driver_rate;
            int wet_gain = (int)lrintf(Clamp(ReverbVolume(left, right) * sample->wet * master_wet, 0, 1) * 2048.0f);
            if (step > 1) {
                dry_left = (int)(dry_left * 2048 / step) / 2048.0f;
                dry_right = (int)(dry_right * 2048 / step) / 2048.0f;
                wet_gain = (int)(wet_gain / step);
            }
            for (size_t i = 0; i < count; ++i) {
                float l, r;
                if (sample->stream) {
                    if (!StreamFrame(sample, &l, &r)) break;
                } else {
                int index = sample->active_buffer;
                size_t length = sample->frames[index];
                if (sample->cursor >= length) {
                    if (length) {
                        sample->resample_previous[0] = sample->pcm[index][(length - 1) * sample->channels];
                        sample->resample_previous[1] = sample->pcm[index][length * sample->channels - 1];
                    }
                    if (sample->buffered) {
                        sample->frames[index] = 0;
                        sample->cursor -= length;
                        index = sample->active_buffer = 1 - index;
                        length = sample->frames[index];
                        if (!length) {
                            sample->cursor = 0;
                            sample->status = AUDIO_DONE;
                            break;
                        }
                    } else if (length && (sample->loops == 0 || sample->remaining_loops > 1)) {
                        double wraps = floor(sample->cursor / length);
                        if (sample->loops) {
                            if (wraps >= sample->remaining_loops) {
                                sample->status = AUDIO_DONE;
                                break;
                            }
                            sample->remaining_loops -= (int)wraps;
                        }
                        sample->cursor = fmod(sample->cursor, (double)length);
                    } else {
                        sample->status = AUDIO_DONE;
                        break;
                    }
                }
                size_t current = (size_t)sample->cursor;
                size_t next = current + 1 < length ? current + 1 : current;
                float fraction = (float)(sample->cursor - current);
                l = sample->pcm[index][current * sample->channels];
                l += (sample->pcm[index][next * sample->channels] - l) * fraction;
                r = l;
                if (sample->channels == 2) {
                    r = sample->pcm[index][current * 2 + 1];
                    r += (sample->pcm[index][next * 2 + 1] - r) * fraction;
                }
                }
                if (step > 1 && !DownsampleFrame(sample, step, &l, &r)) break;
                size_t output = (chunk + i) * output_channels;
                /* The original mono mixer takes a mono source's left gain;
                 * stereo sources add both independently weighted channels. */
                float dry_l = l * dry_left;
                float dry_r = r * dry_right;
                if (driver_channels == 1) {
                    if (sample->channels == 2) dry_l += dry_r;
                    dry_r = dry_l;
                }
                stereo[output] += dry_l;
                if (output_channels == 2) stereo[output + 1] += dry_r;
                int32_t send = ReverbInteger((double)(sample->channels == 2 ? l + r : l) * 32768.0 * wet_gain);
                wet_buffer[i] = (int32_t)((uint32_t)wet_buffer[i] + (uint32_t)send);
                if (wet_gain) wet_active[i] = 1;
                sample->cursor += step;
            }
            if (sample->stream) pthread_cond_signal(&sample->stream->wake);
        }
        for (size_t i = 0; i < count; ++i) {
            int32_t wet[2] = {0, 0};
            if (wet_active[i]) room_reverb.tail = room_reverb.tail_length;
            if (room_reverb.length[0] && room_reverb.tail) {
                ReverbFrame(wet_buffer[i], wet);
                --room_reverb.tail;
            }
            size_t output = (chunk + i) * output_channels;
            for (int c = 0; c < output_channels; ++c) {
                float value = stereo[output + c] + (double)wet[driver_channels == 1 ? 0 : c] / 67108864.0;
                if (mix_peak)
                    *mix_peak = fmaxf(*mix_peak, fabsf(value));
                stereo[output + c] = Clamp(value, -1, 1);
            }
        }
    }
}

void MacAudio_Mix(float *stereo, size_t frames)
{
    pthread_mutex_lock(&mix_mutex);
    MixLocked(stereo, frames, 2, NULL);
    pthread_mutex_unlock(&mix_mutex);
}

static void RecordOutputStats(size_t frames, uint64_t audible, int missed, float peak, float mix_peak)
{
    atomic_fetch_add_explicit(&output_callbacks, 1, memory_order_relaxed);
    atomic_fetch_add_explicit(&output_frames, frames, memory_order_relaxed);
    atomic_fetch_add_explicit(&audible_frames, audible, memory_order_relaxed);
    if (missed)
        atomic_fetch_add_explicit(&lock_misses, 1, memory_order_relaxed);
    if (peak > atomic_load_explicit(&output_peak, memory_order_relaxed))
        atomic_store_explicit(&output_peak, peak, memory_order_relaxed);

    unsigned int slot = atomic_fetch_or(&output_interval, OUTPUT_RECORDING) & OUTPUT_INTERVAL;
    MacAudioStats *stats = &output_intervals[slot].stats;
    ++stats->callbacks;
    stats->frames += frames;
    stats->audible_frames += audible;
    stats->lock_misses += missed;
    stats->peak = fmaxf(stats->peak, peak);
    output_intervals[slot].mix_peak = fmaxf(output_intervals[slot].mix_peak, mix_peak);
    if (missed) {
        uint64_t run = ++output_intervals[slot].miss_run;
        if (run > output_intervals[slot].longest_miss_run)
            output_intervals[slot].longest_miss_run = run;
    } else {
        output_intervals[slot].miss_run = 0;
    }
    atomic_fetch_and(&output_interval, ~OUTPUT_RECORDING);
}

static int RenderOutput(float *pcm, size_t frames, int channels)
{
    float mix_peak = 0, peak = 0;
    uint64_t audible = 0;

    /* Game-thread file I/O, allocation and decoding hold no mixer lock.
     * Render directly from the published state on this callback's clock. */
#if COD2_HOSTED
#include "macos_audio/07.inc"
#else
    pthread_mutex_lock(&mix_mutex);
#endif
    MixLocked(pcm, frames, channels, &mix_peak);
    pthread_mutex_unlock(&mix_mutex);
    for (size_t i = 0; i < frames; ++i) {
        float value = fabsf(pcm[i * channels]);
        if (channels == 2) value = fmaxf(value, fabsf(pcm[i * 2 + 1]));
        peak = fmaxf(peak, value);
        audible += value > 0.00001f;
    }
    RecordOutputStats(frames, audible, 0, peak, mix_peak);
    return audible != 0;
}

#if defined(__APPLE__)
static OSStatus Render(void *refcon, AudioUnitRenderActionFlags *flags, const AudioTimeStamp *timestamp, UInt32 bus, UInt32 frames, AudioBufferList *buffers)
{
    (void)refcon; (void)timestamp; (void)bus;
    if (buffers->mNumberBuffers != 1 || buffers->mBuffers[0].mNumberChannels != (UInt32)driver_channels || buffers->mBuffers[0].mDataByteSize < frames * driver_channels * sizeof(float)) {
        for (UInt32 i = 0; i < buffers->mNumberBuffers; ++i)
            memset(buffers->mBuffers[i].mData, 0, buffers->mBuffers[i].mDataByteSize);
        return kAudio_ParamError;
    }
    if (!RenderOutput(buffers->mBuffers[0].mData, frames, driver_channels))
        *flags |= kAudioUnitRenderAction_OutputIsSilence;
    return noErr;
}
#else
static void SDLCALL Render(void *userdata, Uint8 *stream, int bytes)
{
    (void)userdata;
    const int channels = driver_channels;
    size_t frames = (size_t)bytes / (channels * sizeof(float));
    RenderOutput((float *)stream, frames, channels);
}
#endif

void MacAudio_GetStats(MacAudioStats *stats)
{
    stats->callbacks = atomic_load(&output_callbacks);
    stats->frames = atomic_load(&output_frames);
    stats->audible_frames = atomic_load(&audible_frames);
    stats->lock_misses = atomic_load(&lock_misses);
    stats->peak = atomic_load(&output_peak);
}

static void LogOutputStats(const char *reason, void (*print)(const char *, ...))
{
    unsigned int previous = atomic_fetch_xor(&output_interval, OUTPUT_INTERVAL);
    if (previous & OUTPUT_RECORDING)
        while (atomic_load(&output_interval) & OUTPUT_RECORDING)
            usleep(50);
    unsigned int slot = previous & OUTPUT_INTERVAL;
    MacAudioStats stats = output_intervals[slot].stats;
    uint64_t longest = output_intervals[slot].longest_miss_run;
    float mix_peak = output_intervals[slot].mix_peak;
    memset(&output_intervals[slot], 0, sizeof(output_intervals[slot]));
    print("Audio output (%s): callbacks=%" PRIu64 " frames=%" PRIu64 " audible_frames=%" PRIu64
          " lock_misses=%" PRIu64 " longest_lock_miss_run=%" PRIu64 " peak=%.6f mix_peak=%.6f\n",
          reason, stats.callbacks, stats.frames, stats.audible_frames, stats.lock_misses,
          longest, stats.peak, mix_peak);
}

void MacAudio_LogStats(const char *reason, void (*print)(const char *, ...))
{
#if defined(__APPLE__)
    if (output_unit)
#else
    if (output_device)
#endif
        LogOutputStats(reason, print);
}

int AIL_startup(int flags)
{
    (void)flags;
    last_error[0] = 0;
    return 1;
}

#if COD2_HOSTED
#include "macos_audio/02.inc"
#endif

void *AIL_open_digital_driver(int frequency, int bits, int channels, int flags)
{
#if COD2_HOSTED
#include "macos_audio/03.inc"
#endif
    (void)flags;
    if (frequency < 1000 || frequency > 384000 || (bits != 8 && bits != 16 && bits != 32) || channels < 1 || channels > 2) {
        AudioError("Invalid digital driver format", kAudio_ParamError);
        return NULL;
    }
#if defined(__APPLE__)
    if (output_unit)
        return AUDIO_DRIVER;
    driver_rate = frequency;
    driver_channels = channels;
    memset(&room_reverb, 0, sizeof(room_reverb));
    ConfigureReverb(0);
    AudioComponentDescription description = {
        .componentType = kAudioUnitType_Output,
        .componentSubType = kAudioUnitSubType_DefaultOutput,
        .componentManufacturer = kAudioUnitManufacturer_Apple
    };
    AudioComponent component = AudioComponentFindNext(NULL, &description);
    if (!component) {
        AudioError("Default output AudioUnit unavailable", kAudio_ParamError);
        return NULL;
    }
    OSStatus error = AudioComponentInstanceNew(component, &output_unit);
    AudioStreamBasicDescription format = {
        .mSampleRate = driver_rate, .mFormatID = kAudioFormatLinearPCM,
        .mFormatFlags = kAudioFormatFlagsNativeFloatPacked,
        .mBytesPerPacket = channels * sizeof(float), .mFramesPerPacket = 1,
        .mBytesPerFrame = channels * sizeof(float),
        .mChannelsPerFrame = channels, .mBitsPerChannel = 32
    };
    AURenderCallbackStruct callback = { Render, NULL };
    if (!error)
        error = AudioUnitSetProperty(output_unit, kAudioUnitProperty_StreamFormat, kAudioUnitScope_Input, 0, &format, sizeof(format));
    if (!error)
        error = AudioUnitSetProperty(output_unit, kAudioUnitProperty_SetRenderCallback, kAudioUnitScope_Input, 0, &callback, sizeof(callback));
    if (!error)
        error = AudioUnitInitialize(output_unit);
    if (!error)
        error = AudioOutputUnitStart(output_unit);
    if (error) {
        if (output_unit)
            AudioComponentInstanceDispose(output_unit);
        output_unit = NULL;
        AudioError("AudioUnit output initialization", error);
        return NULL;
    }
    return AUDIO_DRIVER;
#else
    if (output_device)
        return AUDIO_DRIVER;
    driver_rate = frequency;
    driver_channels = channels;
    memset(&room_reverb, 0, sizeof(room_reverb));
    ConfigureReverb(0);
    /* Retail MSS_Init opens the requested mix rate and speaker count. Keep
     * SDL's callback in the same format as the mixer clock and channel math. */
    SDL_AudioSpec want = { .freq = frequency, .format = AUDIO_F32SYS, .channels = channels,
                          .samples = 1024, .callback = Render };
    if (SDL_InitSubSystem(SDL_INIT_AUDIO) != 0) {
        snprintf(last_error, sizeof(last_error), "SDL audio: %s", SDL_GetError());
        return NULL;
    }
    output_device = SDL_OpenAudioDevice(NULL, 0, &want, NULL, 0);
    if (!output_device) {
        snprintf(last_error, sizeof(last_error), "SDL audio: %s", SDL_GetError());
        SDL_QuitSubSystem(SDL_INIT_AUDIO);
        return NULL;
    }
    SDL_PauseAudioDevice(output_device, 0);
    return AUDIO_DRIVER;
#endif
}

void AIL_shutdown(void)
{
#if defined(__APPLE__)
    if (output_unit) {
        AudioOutputUnitStop(output_unit);
        AudioUnitUninitialize(output_unit);
        AudioComponentInstanceDispose(output_unit);
        output_unit = NULL;
    }
#else
    if (output_device) {
#if COD2_HOSTED
#include "macos_audio/05.inc"
#endif
        SDL_CloseAudioDevice(output_device);
        SDL_QuitSubSystem(SDL_INIT_AUDIO);
        output_device = 0;
    }
#endif
    LockAudio();
    for (int i = 0; i < AUDIO_SAMPLES; ++i) {
        if (samples[i].allocated) {
            CloseStream(&samples[i]);
            ResetSample(&samples[i]);
        }
    }
    memset(samples, 0, sizeof(samples));
    memset(&room_reverb, 0, sizeof(room_reverb));
    UnlockAudio();
}

int AIL_set_preference(int number, int value)
{
    if (number < 0 || number >= (int)(sizeof(preferences) / sizeof(preferences[0])))
        return 0;
    int old = preferences[number];
    preferences[number] = value;
    return old;
}

const char *AIL_last_error(void) { return last_error; }
void AIL_set_redist_directory(const char *directory) { (void)directory; }
int AIL_digital_CPU_percent(void *driver)
{
    (void)driver;
#if defined(__APPLE__)
    Float32 load = 0;
    UInt32 size = sizeof(load);
    if (output_unit)
        AudioUnitGetProperty(output_unit, kAudioUnitProperty_CPULoad, kAudioUnitScope_Global, 0, &load, &size);
    return (int)(Clamp(load, 0, 1) * 100);
#else
    return 0;
#endif
}

static MacAudioSample *AllocateSample(void)
{
    MacAudioSample *sample = NULL;
    for (int i = 0; i < AUDIO_SAMPLES; ++i) {
        if (!samples[i].allocated) {
            sample = &samples[i];
            /* Fresh 2D allocation must not inherit a released 3D slot's type.
               In-place resets still preserve the type for 3D sample setup. */
            sample->spatial = 0;
            ResetSample(sample);
            break;
        }
    }
    return sample;
}

void *AIL_allocate_sample_handle(void *driver)
{
    if (driver != AUDIO_DRIVER)
        return NULL;
    LockAudio();
    MacAudioSample *sample = AllocateSample();
    UnlockAudio();
    if (!sample)
        AudioError("Audio sample limit reached", -ENOMEM);
    return sample;
}

void AIL_release_sample_handle(void *handle)
{
    LockAudio();
    MacAudioSample *sample = FindSample(handle);
    if (sample) {
        CloseStream(sample);
        ResetSample(sample);
        sample->allocated = 0;
    }
    UnlockAudio();
}

void AIL_init_sample(void *handle)
{
    LockAudio();
    MacAudioSample *sample = FindSample(handle);
    if (sample) {
        CloseStream(sample);
        ResetSample(sample);
    }
    UnlockAudio();
}

#define SAMPLE_SETTER(name, args, body) \
    void name args { \
        LockAudio(); \
        MacAudioSample *sample = FindSample(handle); \
        if (sample) { body; } \
        UnlockAudio(); \
    }
#define SAMPLE_GETTER(type, name, fallback, expression) \
    type name(void *handle) { \
        LockAudio(); \
        MacAudioSample *sample = FindSample(handle); \
        type result = sample ? (expression) : (fallback); \
        UnlockAudio(); \
        return result; \
    }

SAMPLE_SETTER(AIL_set_sample_type, (void *handle, int format, int flags), (void)flags; sample->format = format; sample->prepared = 0)
SAMPLE_SETTER(AIL_set_sample_adpcm_block_size, (void *handle, int size), sample->block_size = size; sample->prepared = 0)
SAMPLE_SETTER(AIL_set_sample_playback_rate, (void *handle, int rate), sample->rate = rate > 0 ? rate : driver_rate)
SAMPLE_GETTER(int, AIL_sample_playback_rate, 0, sample->rate)
SAMPLE_SETTER(AIL_stop_sample, (void *handle), sample->status = AUDIO_STOPPED)
SAMPLE_SETTER(AIL_end_sample, (void *handle), sample->status = AUDIO_DONE; sample->cursor = 0; memset(sample->resample_previous, 0, sizeof(sample->resample_previous)))
SAMPLE_GETTER(unsigned long, AIL_sample_status, 1, (unsigned long)sample->status)
SAMPLE_SETTER(AIL_set_sample_volume_levels, (void *handle, float left, float right), sample->left = Clamp(left, 0, 4); sample->right = Clamp(right, 0, 4))
SAMPLE_SETTER(AIL_set_sample_reverb_levels, (void *handle, float dry, float wet), sample->dry = Clamp(dry, 0, 1); sample->wet = Clamp(wet, 0, 1))
SAMPLE_SETTER(AIL_set_sample_loop_count, (void *handle, int count), sample->loops = sample->remaining_loops = count > 0 ? count : 0)
SAMPLE_SETTER(AIL_set_sample_ms_position, (void *handle, int ms), sample->cursor = fmax(0, (double)ms * sample->rate / 1000.0))

void AIL_set_sample_address(void *handle, const void *data, int size)
{
    LockAudio();
    MacAudioSample *sample = FindSample(handle);
    if (sample) {
        sample->generation = ++sample_generation;
        float *first = sample->pcm[0], *second = sample->pcm[1];
        sample->pcm[0] = sample->pcm[1] = NULL;
        sample->frames[0] = sample->frames[1] = 0;
        sample->source = data;
        sample->source_bytes = size > 0 ? (size_t)size : 0;
        sample->prepared = sample->buffered = 0;
        memset(sample->resample_previous, 0, sizeof(sample->resample_previous));
        sample->cursor = 0;
        FreePCM(first, second);
    }
    UnlockAudio();
}

void AIL_resume_sample(void *handle)
{
    LockAudio();
    MacAudioSample *sample = FindSample(handle);
    if (sample) {
        PrepareSample(sample);
        if (sample->frames[sample->active_buffer])
            sample->status = AUDIO_PLAYING;
    }
    UnlockAudio();
}

void AIL_sample_volume_levels(void *handle, float *left, float *right)
{
    LockAudio();
    MacAudioSample *sample = FindSample(handle);
    if (left) *left = sample ? sample->left : 0;
    if (right) *right = sample ? sample->right : 0;
    UnlockAudio();
}

void AIL_sample_volume_pan(void *handle, float *volume, float *pan)
{
    float left, right;
    AIL_sample_volume_levels(handle, &left, &right);
    if (volume) *volume = fmaxf(left, right);
    if (pan) *pan = left + right ? right / (left + right) : 0.5f;
}

unsigned long AIL_sample_position(void *handle)
{
    LockAudio();
    MacAudioSample *sample = FindSample(handle);
    unsigned long result = 0;
    if (sample) {
        size_t frames = sample->frames[sample->active_buffer];
        result = frames ? (unsigned long)(fmin(sample->cursor, frames) * sample->source_bytes / frames) : 0;
    }
    UnlockAudio();
    return result;
}

void AIL_sample_ms_position(void *handle, long *total, long *current)
{
    LockAudio();
    MacAudioSample *sample = FindSample(handle);
    if (sample)
        PrepareSample(sample);
    if (total) *total = sample && sample->rate ? (long)(sample->frames[sample->active_buffer] * 1000.0 / sample->rate) : 0;
    if (current) *current = sample && sample->rate ? (long)(sample->cursor * 1000.0 / sample->rate) : 0;
    UnlockAudio();
}

int AIL_sample_buffer_ready(void *handle)
{
    LockAudio();
    MacAudioSample *sample = FindSample(handle);
    int ready = -1;
    if (sample) {
        for (int i = 0; i < 2; ++i)
            if (!sample->frames[i]) { ready = i; break; }
    }
    UnlockAudio();
    return ready;
}

void AIL_load_sample_buffer(void *handle, int index, const void *data, int size)
{
    if (index < 0 || index > 1 || size < 0)
        return;
    LockAudio();
    MacAudioSample *sample = FindSample(handle);
    if (sample && size && !sample->frames[index]) {
        MacAudioSoundInfo info = SampleInfo(sample, data, (size_t)size);
        float *pcm = NULL;
        size_t frames = 0;
        int channels, rate;
        pthread_mutex_unlock(&mix_mutex);
        int prepared = DecodeInfo(&info, &pcm, &frames, &channels, &rate);
        pthread_mutex_lock(&mix_mutex);
        if (prepared) {
            sample->generation = ++sample_generation;
            float *old = sample->pcm[index];
            sample->pcm[index] = pcm;
            sample->frames[index] = frames;
            sample->channels = channels;
            sample->source_bytes = (size_t)size;
            sample->buffered = sample->prepared = 1;
            if (sample->status != AUDIO_PLAYING) {
                sample->active_buffer = index;
                sample->cursor = 0;
                sample->status = AUDIO_PLAYING;
            }
            FreePCM(old, NULL);
        }
    }
    UnlockAudio();
}

int AIL_minimum_sample_buffer_size(void *driver, int rate, int format)
{
    (void)driver;
    int bytes = ((format & 2) ? 2 : 1) * ((format & 1) ? 2 : 1);
    return rate > 0 ? (rate / 20 + 1) * bytes : 2048;
}

void AIL_set_digital_master_room_type(void *driver, int room)
{
    (void)driver;
    LockAudio();
    if ((unsigned int)room >= 26) room = 0;
    master_dry = 1.0f;
    master_wet = room_parameters[room][0];
    ConfigureReverb(room);
    UnlockAudio();
}

void AIL_set_digital_master_reverb_levels(void *driver, float dry, float wet)
{
    (void)driver;
    LockAudio();
    master_dry = Clamp(dry, 0, 1);
    master_wet = Clamp(wet, 0, 1);
    UnlockAudio();
}

int AIL_WAV_info(const void *data, void *result)
{
    if (!data || !result)
        return 0;
    const unsigned char *wave = data;
    if (memcmp(wave, "RIFF", 4) || memcmp(wave + 8, "WAVE", 4))
        return AudioError("Not a RIFF WAVE file", kAudioFileUnsupportedFileTypeError);
    size_t length = (size_t)Read32(wave + 4) + 8;
    if (length < 12 || length > AUDIO_MAX_BYTES)
        return AudioError("Invalid RIFF length", kAudio_ParamError);
    MacAudioSoundInfo info = { 0 };
    for (size_t offset = 12; offset + 8 <= length;) {
        size_t bytes = Read32(wave + offset + 4);
        if (bytes > length - offset - 8)
            return AudioError("WAV chunk exceeds RIFF length", kAudio_ParamError);
        const unsigned char *chunk = wave + offset + 8;
        if (!memcmp(wave + offset, "fmt ", 4) && bytes >= 16) {
            info.format = Read16(chunk);
            info.channels = Read16(chunk + 2);
            info.rate = Read32(chunk + 4);
            info.block_size = Read16(chunk + 12);
            info.bits = Read16(chunk + 14);
            /* WAVE_FORMAT_EXTENSIBLE (used by some mod IWDs): the real format
               is the first word of a KSDATAFORMAT_SUBTYPE GUID. */
            static const unsigned char subtype_tail[14] = { 0x00, 0x00, 0x00, 0x00, 0x10, 0x00, 0x80,
                                                            0x00, 0x00, 0xaa, 0x00, 0x38, 0x9b, 0x71 };
            if (info.format == 0xfffe && bytes >= 40 && !memcmp(chunk + 26, subtype_tail, sizeof(subtype_tail)))
                info.format = Read16(chunk + 24);
        } else if (!memcmp(wave + offset, "data", 4)) {
            info.data_ptr = info.initial_ptr = chunk;
            info.data_len = bytes;
        } else if (!memcmp(wave + offset, "fact", 4) && bytes >= 4) {
            info.samples = Read32(chunk);
        }
        offset += 8 + bytes + (bytes & 1);
    }
    if (!info.data_ptr || !info.block_size || info.channels < 1 || info.channels > 2 || !info.rate || (info.format != 1 && info.format != 3 && info.format != 0x11))
        return AudioError("Unsupported or incomplete WAV", kAudioFileUnsupportedDataFormatError);
    if (!info.samples) {
        if (info.format == 0x11) {
            if (info.block_size < (unsigned long)info.channels * 4)
                return AudioError("Invalid IMA ADPCM header", kAudio_ParamError);
            info.samples = info.data_len / info.block_size * ((info.block_size - 4 * info.channels) * 2 / info.channels + 1);
        } else {
            info.samples = info.data_len / info.block_size;
        }
    }
    memcpy(result, &info, sizeof(info));
    return 1;
}

int AIL_size_processed_digital_audio(int rate, int format, int count, const void *mixinfo)
{
    if (rate <= 0 || count != 1 || !mixinfo)
        return AudioError("Unsupported digital mix request", kAudio_ParamError);
    const MacAudioSoundInfo *info = mixinfo;
    if (!info->rate)
        return 0;
    uint64_t frames = (uint64_t)ceil((double)info->samples * rate / info->rate);
    unsigned int bytes = ((format & 2) ? 2 : 1) * ((format & 8) ? 4 : ((format & 1) ? 2 : 1));
    if (frames > INT_MAX / bytes)
        return 0;
    return (int)(frames * bytes);
}

long AIL_process_digital_audio(void *dest, long size, unsigned long rate, unsigned long format, long count, const void *mixinfo)
{
    if (!dest || size < 0 || rate < 1000 || rate > 384000 || count != 1 || !mixinfo)
        return AudioError("Unsupported digital mix request", kAudio_ParamError);
    float *pcm = NULL;
    size_t frames;
    int channels, source_rate;
    if (!DecodeInfo(mixinfo, &pcm, &frames, &channels, &source_rate))
        return 0;
    int output_channels = (format & 2) ? 2 : 1;
    int bits = (format & 8) ? 32 : ((format & 1) ? 16 : 8);
    size_t bytes_per_frame = (size_t)output_channels * bits / 8;
    size_t output_frames = (size_t)ceil((double)frames * rate / source_rate);
    if (output_frames > (size_t)size / bytes_per_frame)
        output_frames = (size_t)size / bytes_per_frame;
    for (size_t i = 0; i < output_frames; ++i) {
        double position = (double)i * source_rate / rate;
        size_t a = (size_t)position;
        if (a >= frames)
            a = frames ? frames - 1 : 0;
        size_t b = a + 1 < frames ? a + 1 : a;
        float fraction = (float)(position - a);
        for (int c = 0; c < output_channels; ++c) {
            int input = channels == 1 ? 0 : c;
            float value = frames ? pcm[a * channels + input] * (1 - fraction) + pcm[b * channels + input] * fraction : 0;
            if (channels == 2 && output_channels == 1)
                value = (value + pcm[a * 2 + 1] * (1 - fraction) + pcm[b * 2 + 1] * fraction) * 0.5f;
            value = Clamp(value, -1, 1);
            unsigned char *out = (unsigned char *)dest + (i * output_channels + c) * bits / 8;
            if (bits == 8)
                *out = (unsigned char)lrintf((value + 1) * 127.5f);
            else if (bits == 16)
                Write16(out, (unsigned int)(int16_t)lrintf(value * 32767));
            else
                Write32(out, (unsigned int)(int32_t)llrint((double)value * 2147483647));
        }
    }
    free(pcm);
    return (long)(output_frames * bytes_per_frame);
}

void AIL_set_file_callbacks(MacAudioOpenCallback open_cb, MacAudioCloseCallback close_cb, MacAudioSeekCallback seek_cb, MacAudioReadCallback read_cb)
{
    file_open = open_cb; file_close = close_cb; file_seek = seek_cb; file_read = read_cb;
}

/* Miles opens a seekable stream and services bounded buffers on a worker.
 * CoreAudio supplies the decoder here; neither file reads nor decoding run in
 * the render callback. CoreAudio may scan the encoded stream for its duration
 * at open; retain overlapping reads so compressed IWD callbacks stay forward.
 * Without CoreAudio (Windows) the whole file is decoded when the stream opens,
 * with SDL for WAV and minimp3 for MP3, and the same worker feeds the ring
 * from memory, so starting, seeking and looping behave the same. */
#if defined(__APPLE__)
static OSStatus StreamRead(void *client, SInt64 position, UInt32 count, void *buffer, UInt32 *actual)
{
    MacAudioStream *stream = client;
    *actual = 0;
    if (position < 0 || (uint64_t)position > stream->bytes) return kAudioFilePositionError;
    if (count > stream->bytes - (size_t)position) count = (UInt32)(stream->bytes - (size_t)position);
    if (stream->disk) {
        if (fseeko(stream->disk, position, SEEK_SET)) return kAudioFilePositionError;
        *actual = (UInt32)fread(buffer, 1, count, stream->disk);
        return ferror(stream->disk) ? kAudioFileUnspecifiedError : noErr;
    }
    while (*actual < count) {
        size_t offset = (size_t)position + *actual;
        size_t end = stream->encoded_first + stream->encoded_count;
        if (offset < stream->encoded_first || offset > end) {
            stream->encoded_first = offset;
            stream->encoded_count = 0;
            end = offset;
        }
        if (offset < end) {
            size_t available = end - offset;
            if (available > count - *actual) available = count - *actual;
            memcpy((char *)buffer + *actual,
                stream->encoded + offset - stream->encoded_first, available);
            *actual += (UInt32)available;
            continue;
        }
        /* Keep the previous half when advancing the window. MP3 metadata
         * scans reread packet headers behind their preceding read's end;
         * discarding the whole window would still rewind an IWD at each edge. */
        if (stream->encoded_count == stream->encoded_capacity) {
            size_t retain = stream->encoded_count / 2;
            size_t discard = stream->encoded_count - retain;
            memmove(stream->encoded, stream->encoded + discard, retain);
            stream->encoded_first += discard;
            stream->encoded_count = retain;
        }
        if (end > LONG_MAX || stream->seek(stream->handle, (long)end, 0) < 0)
            return kAudioFilePositionError;
        size_t fill = stream->encoded_capacity - stream->encoded_count;
        if (fill > stream->bytes - end) fill = stream->bytes - end;
        size_t added = 0;
        while (added < fill) {
            unsigned long got = stream->read(stream->handle,
                stream->encoded + stream->encoded_count, fill - added);
            if (!got) break;
            if (got > fill - added) return kAudioFileUnspecifiedError;
            stream->encoded_count += got;
            added += got;
        }
        if (!added) break;
    }
    return noErr;
}

static SInt64 StreamSize(void *client) { return (SInt64)((MacAudioStream *)client)->bytes; }
#endif

static void DisposeStream(MacAudioStream *stream)
{
#if defined(__APPLE__)
    if (stream->decoder) ExtAudioFileDispose(stream->decoder);
    if (stream->file) AudioFileClose(stream->file);
#else
    free(stream->decoded);
#endif
    if (stream->disk) fclose(stream->disk);
    else if (stream->close) stream->close(stream->handle);
    pthread_cond_destroy(&stream->wake);
#if COD2_HOSTED
    free(stream->mp3);
#endif
    free(stream->ring);
    free(stream->encoded);
    free(stream);
}

/* Both locks are held. Detach first, then let the worker finish before
 * the control thread can reuse this sample slot. */
static void CloseStream(MacAudioSample *sample)
{
    MacAudioStream *stream = sample->stream;
    if (!stream)
        return;

    sample->status = AUDIO_STOPPED;
    sample->stream = NULL;
    stream->stop = 1;
    pthread_cond_signal(&stream->wake);
    pthread_mutex_unlock(&mix_mutex);
    if (stream->started)
        pthread_join(stream->thread, NULL);
    DisposeStream(stream);
    pthread_mutex_lock(&mix_mutex);
}

static void *StreamWorker(void *context)
{
    MacAudioStream *stream = context;
    uint64_t serial = 0;
    float pcm[4096 * 2];
    pthread_mutex_lock(&mix_mutex);
    while (!stream->stop) {
        uint64_t cursor = (uint64_t)stream->sample->cursor;
        int reposition = serial != stream->serial;
        if (reposition) {
            serial = stream->serial;
            stream->first = stream->end = cursor;
        }
        size_t available = stream->end > cursor ? (size_t)(stream->end - cursor) : 0;
        if (available >= STREAM_FRAMES - 1) {
            pthread_cond_wait(&stream->wake, &mix_mutex);
            continue;
        }
        uint64_t start = stream->end;
        uint64_t limit = stream->sample->loops ? (uint64_t)stream->length * stream->sample->loops : UINT64_MAX;
        if (start >= limit) {
            pthread_cond_wait(&stream->wake, &mix_mutex);
            continue;
        }
        size_t position = start % stream->length;
        UInt32 frames = (UInt32)(STREAM_FRAMES - 1 - available);
        if (frames > 4096) frames = 4096;
        if (frames > stream->length - position) frames = (UInt32)(stream->length - position);
        if (frames > limit - start) frames = (UInt32)(limit - start);
        pthread_mutex_unlock(&mix_mutex);
        OSStatus error = noErr;
#if defined(__APPLE__)
        if (reposition || position == 0) error = ExtAudioFileSeek(stream->decoder, (SInt64)position);
        AudioBufferList buffers = { .mNumberBuffers = 1,
            .mBuffers = {{ (UInt32)stream->channels, frames * stream->channels * sizeof(float), pcm }} };
        if (!error) error = ExtAudioFileRead(stream->decoder, &frames, &buffers);
#else
        memcpy(pcm, stream->decoded + position * stream->channels, frames * stream->channels * sizeof(float));
#endif
        pthread_mutex_lock(&mix_mutex);
        if (stream->stop) break;
        if (serial != stream->serial) continue; /* A seek invalidated this decode. */
        if (error || !frames) {
            stream->failed = 1;
            break;
        }
        size_t offset = start % STREAM_FRAMES;
        size_t first = STREAM_FRAMES - offset;
        if (first > frames)
            first = frames;
        size_t stride = stream->channels * sizeof(float);
        memcpy(stream->ring + offset * stream->channels, pcm, first * stride);
        memcpy(stream->ring, pcm + first * stream->channels, (frames - first) * stride);
        stream->end += frames;
        if (stream->end - stream->first > STREAM_FRAMES)
            stream->first = stream->end - STREAM_FRAMES;
    }
    pthread_mutex_unlock(&mix_mutex);
    return NULL;
}

#if COD2_HOSTED
#include "macos_audio/06.inc"
#endif

/* Called under mix_mutex; an empty buffer pauses consumption until the worker
 * catches up. A finite stream stops at its media length; loop prefetch wraps
 * the decoder without inserting silence at the loop boundary. */
static int StreamFrame(MacAudioSample *sample, float *left, float *right)
{
    MacAudioStream *stream = sample->stream;
    if (stream->failed || (sample->loops && sample->cursor >= (double)stream->length * sample->loops)) {
        sample->status = AUDIO_DONE;
        return 0;
    }
    uint64_t current = (uint64_t)sample->cursor, next = current + 1;
    if (current % stream->length == stream->length - 1) next = current;
    if (sample->loops && next >= (uint64_t)stream->length * sample->loops) next = current;
#if COD2_HOSTED
    if (stream->mp3 && !EnsureStreamFrame(sample, current, next)) return 0;
#endif
    if (current < stream->first || next >= stream->end) return 0;
    float fraction = (float)(sample->cursor - current);
    size_t a = (current % STREAM_BUFFER_FRAMES(stream)) * stream->channels;
    size_t b = (next % STREAM_BUFFER_FRAMES(stream)) * stream->channels;
    *left = stream->ring[a] + (stream->ring[b] - stream->ring[a]) * fraction;
    *right = stream->channels == 2 ? stream->ring[a + 1] + (stream->ring[b + 1] - stream->ring[a + 1]) * fraction : *left;
    return 1;
}

extern FILE *FS_FileOpen(const char *filename, const char *mode);

void *AIL_open_stream(void *driver, const char *name, int memory)
{
    (void)memory;
    if (driver != AUDIO_DRIVER || !name || !*name) return NULL;
    MacAudioStream *stream = calloc(1, sizeof(*stream));
    if (!stream) return NULL;
    pthread_cond_init(&stream->wake, NULL);
    if (file_open && file_close && file_seek && file_read) {
        if (!file_open(name, &stream->handle)) { DisposeStream(stream); return NULL; }
        stream->close = file_close; stream->seek = file_seek; stream->read = file_read;
        long length = stream->seek(stream->handle, 0, 2);
        if (length > 0) stream->bytes = (size_t)length;
    } else {
        stream->disk = FS_FileOpen(name, "rb");
        if (stream->disk && !fseeko(stream->disk, 0, SEEK_END)) {
            off_t length = ftello(stream->disk);
            if (length > 0) stream->bytes = (size_t)length;
        }
    }
#if defined(__APPLE__)
    if (stream->bytes && !stream->disk) {
        stream->encoded_capacity = stream->bytes < STREAM_READ_BYTES ? stream->bytes : STREAM_READ_BYTES;
        stream->encoded = malloc(stream->encoded_capacity);
        if (!stream->encoded) { DisposeStream(stream); return NULL; }
    }
    OSStatus error = stream->bytes ? AudioFileOpenWithCallbacks(stream, StreamRead, NULL, StreamSize, NULL, 0, &stream->file) : kAudioFileFileNotFoundError;
    if (!error) error = ExtAudioFileWrapAudioFileID(stream->file, false, &stream->decoder);
    AudioStreamBasicDescription input = {0};
    UInt32 size = sizeof(input);
    if (!error) error = ExtAudioFileGetProperty(stream->decoder, kExtAudioFileProperty_FileDataFormat, &size, &input);
    if (!error && (input.mChannelsPerFrame < 1 || input.mChannelsPerFrame > 2 || input.mSampleRate < 1000 || input.mSampleRate > 384000)) error = kAudio_ParamError;
    AudioStreamBasicDescription output = { .mSampleRate = input.mSampleRate, .mFormatID = kAudioFormatLinearPCM,
        .mFormatFlags = kAudioFormatFlagsNativeFloatPacked, .mBytesPerPacket = input.mChannelsPerFrame * sizeof(float),
        .mFramesPerPacket = 1, .mBytesPerFrame = input.mChannelsPerFrame * sizeof(float),
        .mChannelsPerFrame = input.mChannelsPerFrame, .mBitsPerChannel = 32 };
    if (!error) error = ExtAudioFileSetProperty(stream->decoder, kExtAudioFileProperty_ClientDataFormat, sizeof(output), &output);
    SInt64 length = 0; size = sizeof(length);
    if (!error) error = ExtAudioFileGetProperty(stream->decoder, kExtAudioFileProperty_FileLengthFrames, &size, &length);
    if (!error && length <= 0) error = kAudio_ParamError;
    if (!error) {
        stream->length = (size_t)length;
        stream->channels = (int)input.mChannelsPerFrame;
        stream->ring = malloc(STREAM_FRAMES * stream->channels * sizeof(float));
        if (!stream->ring) error = -ENOMEM;
    }
    if (error) { AudioError("Stream open", error); DisposeStream(stream); return NULL; }
#else
    int stream_rate = 0;
    OSStatus error = kAudioFileFileNotFoundError;
    unsigned char *encoded = stream->bytes && stream->bytes <= AUDIO_MAX_BYTES ? malloc(stream->bytes) : NULL;
    if (encoded) {
        size_t used = 0, length = 0;
        if (stream->disk) {
            if (!fseek(stream->disk, 0, SEEK_SET)) used = fread(encoded, 1, stream->bytes, stream->disk);
        } else if (stream->seek(stream->handle, 0, 0) >= 0) {
            while (used < stream->bytes) {
                unsigned long got = stream->read(stream->handle, encoded + used, (unsigned long)(stream->bytes - used));
                if (!got || got > stream->bytes - used) break;
                used += got;
            }
        }
        error = kAudioFileUnsupportedDataFormatError;
#if COD2_HOSTED
#include "macos_audio/04.inc"
#else
        if (used == stream->bytes && DecodeFile(encoded, used, &stream->decoded, &length, &stream->channels, &stream_rate) && length) {
            stream->length = length;
            stream->ring = malloc(STREAM_FRAMES * stream->channels * sizeof(float));
            error = stream->ring ? noErr : -ENOMEM;
        }
#endif
        free(encoded);
    }
    if (error) { AudioError("Stream open", error); DisposeStream(stream); return NULL; }
#endif
    LockAudio();
    MacAudioSample *sample = AllocateSample();
    if (!sample) {
        UnlockAudio();
        DisposeStream(stream);
        AudioError("Audio sample limit reached", -ENOMEM);
        return NULL;
    }
    sample->stream = stream;
    stream->sample = sample;
    stream->serial = 1;
    sample->frames[0] = stream->length;
#if defined(__APPLE__)
    sample->rate = sample->stream_rate = (int)input.mSampleRate;
#else
    sample->rate = sample->stream_rate = stream_rate;
#endif
    sample->channels = stream->channels;
    sample->source_bytes = stream->bytes;
    sample->format = stream->channels == 2 ? 3 : 1;
    sample->prepared = 1;
    pthread_mutex_unlock(&mix_mutex);
#if !COD2_HOSTED
    int result = pthread_create(&stream->thread, NULL, StreamWorker, stream);
    if (result) {
        pthread_mutex_lock(&mix_mutex);
        CloseStream(sample);
        ResetSample(sample);
        sample->allocated = 0;
        UnlockAudio();
        AudioError("Stream worker", result);
        return NULL;
    }
    stream->started = 1;
#endif
    pthread_mutex_unlock(&audio_mutex);
    return sample;
}

void AIL_close_stream(void *stream) { AIL_release_sample_handle(stream); }
void AIL_pause_stream(void *stream, long pause) { if (pause) AIL_stop_sample(stream); else AIL_resume_sample(stream); }
void AIL_set_stream_volume_levels(void *stream, float l, float r) { AIL_set_sample_volume_levels(stream, l, r); }
void AIL_stream_volume_levels(void *stream, float *l, float *r) { AIL_sample_volume_levels(stream, l, r); }
void AIL_stream_volume_pan(void *stream, float *v, float *p) { AIL_sample_volume_pan(stream, v, p); }
void AIL_set_stream_reverb_levels(void *stream, float d, float w) { AIL_set_sample_reverb_levels(stream, d, w); }
void AIL_set_stream_playback_rate(void *stream, int rate) { AIL_set_sample_playback_rate(stream, rate); }
int AIL_stream_playback_rate(void *stream) { return AIL_sample_playback_rate(stream); }
void AIL_set_stream_loop_count(void *handle, int loops)
{
    LockAudio();
    MacAudioSample *sample = FindSample(handle);
    if (sample) {
        sample->loops = sample->remaining_loops = loops > 0 ? loops : 0;
        if (sample->stream) pthread_cond_signal(&sample->stream->wake);
    }
    UnlockAudio();
}
long AIL_stream_status(void *stream) { return (long)AIL_sample_status(stream); }
/* Miles stream time uses file metadata independently of playback pitch.
   Keep the decoded media rate for streams; ordinary samples retain their rate. */
void AIL_set_stream_ms_position(void *stream, int ms)
{
    LockAudio();
    MacAudioSample *sample = FindSample(stream);
    if (sample) {
        int rate = sample->stream_rate ? sample->stream_rate : sample->rate;
        sample->cursor = fmax(0, (double)ms * rate / 1000.0);
#if !COD2_HOSTED
        if (sample->stream) {
            sample->stream->first = sample->stream->end = (uint64_t)sample->cursor;
            ++sample->stream->serial;
            pthread_cond_signal(&sample->stream->wake);
        }
#else
        if (sample->stream) sample->stream->seekFrame = (uint64_t)sample->cursor;
#endif
    }
    UnlockAudio();
}

void AIL_stream_ms_position(void *stream, long *total, long *current)
{
    LockAudio();
    MacAudioSample *sample = FindSample(stream);
    if (sample)
        PrepareSample(sample);
    int rate = sample ? (sample->stream_rate ? sample->stream_rate : sample->rate) : 0;
    if (total) *total = rate ? (long)(sample->frames[sample->active_buffer] * 1000.0 / rate) : 0;
    double position = sample ? sample->cursor : 0;
    if (sample && sample->stream && sample->status != AUDIO_DONE)
        position = fmod(position, (double)sample->stream->length);
    if (current) *current = rate ? (long)(position * 1000.0 / rate) : 0;
    UnlockAudio();
}
SAMPLE_GETTER(int, AIL_is_3D_stream, 0, sample->spatial)

void AIL_stream_info(void *handle, int *datarate, int *format, int *length, int *memory)
{
    LockAudio();
    MacAudioSample *sample = FindSample(handle);
    if (format) *format = sample ? sample->format : 0;
    if (datarate) *datarate = sample ? sample->rate * sample->channels * 2 : 0;
    if (length) *length = sample ? (int)sample->source_bytes : 0;
    if (memory) *memory = sample ? (int)((sample->stream ? STREAM_BUFFER_FRAMES(sample->stream) : sample->frames[0]) * sample->channels * sizeof(float)) : 0;
    UnlockAudio();
}

int AIL_enumerate_3D_providers(void *next, void **provider, const char **name)
{
    unsigned long *enumerator = next;
    if (!enumerator || *enumerator)
        return 0;
    *enumerator = 1;
    *provider = AUDIO_PROVIDER;
    *name = "Miles Fast 2D Positional Audio";
    return 1;
}

int AIL_open_3D_provider(void *provider) { return provider == AUDIO_PROVIDER ? 0 : 1; }
void AIL_close_3D_provider(void *provider) { (void)provider; }
void AIL_3D_provider_attribute(void *provider, const char *name, void *value)
{
    if (provider == AUDIO_PROVIDER && value && name && !strcmp(name, "Maximum supported samples"))
        *(int *)value = AUDIO_SAMPLES;
}
void *AIL_allocate_3D_sample_handle(void *provider)
{
    void *handle = provider == AUDIO_PROVIDER ? AIL_allocate_sample_handle(AUDIO_DRIVER) : NULL;
    LockAudio();
    MacAudioSample *sample = FindSample(handle);
    if (sample)
        sample->spatial = 1;
    UnlockAudio();
    return handle;
}
void AIL_stop_3D_sample(void *sample) { AIL_stop_sample(sample); }
void AIL_resume_3D_sample(void *sample) { AIL_resume_sample(sample); }
void AIL_end_3D_sample(void *sample) { AIL_end_sample(sample); }
void AIL_set_3D_sample_volume(void *sample, float volume) { AIL_set_sample_volume_levels(sample, volume, volume); }
SAMPLE_GETTER(float, AIL_3D_sample_volume, 0, sample->left)
void AIL_set_3D_sample_playback_rate(void *sample, int rate) { AIL_set_sample_playback_rate(sample, rate); }
int AIL_3D_sample_playback_rate(void *sample) { return AIL_sample_playback_rate(sample); }
void AIL_set_3D_sample_loop_count(void *sample, int loops) { AIL_set_sample_loop_count(sample, loops); }
unsigned long AIL_3D_sample_status(void *sample) { return AIL_sample_status(sample); }
SAMPLE_GETTER(int, AIL_3D_sample_length, 0, (int)sample->source_bytes)
unsigned long AIL_3D_sample_offset(void *sample) { return AIL_sample_position(sample); }
SAMPLE_SETTER(AIL_set_3D_sample_offset, (void *handle, int offset), sample->cursor = sample->source_bytes ? fmax(0, (double)offset) * sample->frames[0] / sample->source_bytes : 0)
void AIL_set_3D_room_type(void *provider, int room) { AIL_set_digital_master_room_type(provider, room); }
void AIL_set_3D_rolloff_factor(void *provider, float factor)
{
    (void)provider;
    LockAudio(); rolloff = Clamp(factor, 0, 10); UnlockAudio();
}
void AIL_set_3D_distance_factor(void *provider, float factor)
{
    (void)provider;
    LockAudio(); distance_factor = Clamp(factor, 0.00001f, 1000); UnlockAudio();
}
SAMPLE_SETTER(AIL_set_3D_sample_distances, (void *handle, float min, float max), sample->min_distance = fmaxf(min, 0); sample->max_distance = fmaxf(max, sample->min_distance + 1))
SAMPLE_SETTER(AIL_set_3D_sample_effects_level, (void *handle, float wet), sample->wet = Clamp(wet, 0, 1))

int AIL_set_3D_sample_info(void *handle, const void *metadata)
{
    LockAudio();
    MacAudioSample *sample = FindSample(handle);
    if (!sample) {
        UnlockAudio();
        return 0;
    }
    /* Alias start may resume even after failure, so discard the old sound first. */
    CloseStream(sample);
    ResetSample(sample);
    uint64_t generation = sample->generation;
    UnlockAudio();

    float *pcm = NULL;
    size_t frames;
    int channels, rate;
    if (!DecodeInfo(metadata, &pcm, &frames, &channels, &rate))
        return 0;

    LockAudio();
    sample = FindSample(handle);
    int result = sample && sample->generation == generation;
    if (result) {
        sample->pcm[0] = pcm;
        sample->frames[0] = frames;
        sample->channels = channels;
        sample->rate = rate;
        sample->source_bytes = ((const MacAudioSoundInfo *)metadata)->data_len;
        sample->prepared = 1;
    }
    UnlockAudio();
    if (!result)
        free(pcm);
    return result;
}

void AIL_set_3D_position(void *handle, float x, float y, float z)
{
    LockAudio();
    MacAudioSample *sample = FindSample(handle);
    float *position = handle == (void *)(intptr_t)-1 ? listener : (sample ? sample->position : NULL);
    if (position) { position[0] = x; position[1] = y; position[2] = z; }
    UnlockAudio();
}

void AIL_3D_position(void *handle, float *x, float *y, float *z)
{
    LockAudio();
    MacAudioSample *sample = FindSample(handle);
    float *position = handle == (void *)(intptr_t)-1 ? listener : (sample ? sample->position : NULL);
    if (x) *x = position ? position[0] : 0;
    if (y) *y = position ? position[1] : 0;
    if (z) *z = position ? position[2] : 0;
    UnlockAudio();
}
void AIL_set_3D_stream_position(void *stream, float x, float y, float z) { AIL_set_3D_position(stream, x, y, z); }

int MacAudio_PlayTone(double seconds)
{
    if (seconds <= 0 || seconds > 10)
        return 0;
    if (!AIL_startup(0))
        return 0;
    void *driver = AIL_open_digital_driver(AUDIO_RATE, 16, 2, 0);
    if (!driver)
        return 0;
    void *sample = AIL_allocate_sample_handle(driver);
    if (!sample)
        return 0;
    size_t count = (size_t)(AUDIO_RATE * seconds);
    int16_t *tone = malloc(count * sizeof(*tone));
    if (!tone) { AIL_release_sample_handle(sample); return 0; }
    for (size_t i = 0; i < count; ++i) {
        double envelope = fmin(1.0, fmin(i / 480.0, (count - i) / 480.0));
        tone[i] = (int16_t)(sin(i * 440.0 * 6.283185307179586 / AUDIO_RATE) * 5000 * envelope);
    }
    AIL_set_sample_type(sample, 1, 0);
    AIL_set_sample_address(sample, tone, (int)(count * sizeof(*tone)));
    AIL_set_sample_playback_rate(sample, AUDIO_RATE);
    MacAudioStats before, after;
    MacAudio_GetStats(&before);
    AIL_resume_sample(sample);
    for (int i = 0; i < (int)(seconds * 100) + 100 && AIL_sample_status(sample) == AUDIO_PLAYING; ++i)
        usleep(10000);
    MacAudio_GetStats(&after);
    int success = after.callbacks > before.callbacks && after.audible_frames > before.audible_frames && AIL_sample_status(sample) == AUDIO_DONE;
    AIL_release_sample_handle(sample);
    free(tone);
    return success;
}
#endif
