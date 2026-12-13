/* Included by src/platform/macos_audio.c after the platform stream worker.
 * The game worker owns file I/O. The page mixes only from resident bytes and
 * a fixed PCM ring, without waiting on a decoder thread or growing the heap. */
typedef struct CompressedStream {
    mp3dec_t decoder;
    float pcm[MINIMP3_MAX_SAMPLES_PER_FRAME];
    size_t bytes;
    int samplesPerFrame;
    unsigned offsets[];
} CompressedStream;

static int DecodeStreamPacket(MacAudioStream *stream, unsigned packet)
{
    CompressedStream *mp3 = stream->mp3;
    unsigned offset = mp3->offsets[packet];
    mp3dec_frame_info_t info;
    int count = mp3dec_decode_frame(&mp3->decoder, stream->encoded + offset,
                                    (int)(mp3->bytes - offset), mp3->pcm, &info);
    return count == mp3->samplesPerFrame && info.channels == stream->channels && !info.frame_offset;
}

/* Seek in units of source samples. Rebuild the bit reservoir and synthesis
 * history before the first requested packet, even for a fractional cursor. */
static int FillStreamWindow(MacAudioStream *stream, uint64_t first, uint64_t last)
{
    CompressedStream *mp3 = stream->mp3;
    const unsigned block = mp3->samplesPerFrame;
    if (last - first > STREAM_FRAMES - 2 * block) return 0;
    if (first < stream->first || first > stream->end + block) {
        unsigned packet = (first % stream->length) / block;
        mp3dec_init(&mp3->decoder);
        for (unsigned i = packet > 12 ? packet - 12 : 0; i < packet; ++i)
            DecodeStreamPacket(stream, i);
        stream->first = stream->end = first - first % block;
    }
    while (stream->end <= last) {
        unsigned packet = (stream->end % stream->length) / block;
        if (!packet) mp3dec_init(&mp3->decoder);
        if (!DecodeStreamPacket(stream, packet)) return 0;
        size_t at = stream->end % STREAM_FRAMES;
        size_t head = STREAM_FRAMES - at;
        if (head > block) head = block;
        size_t stride = sizeof(float) * stream->channels;
        memcpy(stream->ring + at * stream->channels, mp3->pcm, head * stride);
        if (head < block)
            memcpy(stream->ring, mp3->pcm + head * stream->channels, (block - head) * stride);
        stream->end += block;
        if (stream->end - stream->first > STREAM_FRAMES)
            stream->first = stream->end - STREAM_FRAMES;
    }
    return 1;
}

/* Downsampling can use the preceding sample and more than one sample
 * ahead. Keep absolute positions across loop boundaries. */
static int EnsureStreamFrame(MacAudioSample *sample, uint64_t current, uint64_t next)
{
    MacAudioStream *stream = sample->stream;
    uint64_t first = current ? current - 1 : 0;
    uint64_t last = next;
    if (sample->rate > driver_rate) {
        last = (uint64_t)(sample->cursor + (double)sample->rate / driver_rate);
        if (sample->loops && last >= (uint64_t)stream->length * sample->loops)
            last = (uint64_t)stream->length * sample->loops - 1;
    }
    if (first >= stream->first && last < stream->end) return 1;
    if (FillStreamWindow(stream, first, last)) return 1;
    stream->failed = 1;
    sample->status = AUDIO_DONE;
    return 0;
}

/* Use the decoder's own header scan. Leave short, mixed or irregular streams
 * to the existing full decoder. The index never outlives its input. */
static int OpenCompressedStream(MacAudioStream *stream, unsigned char *data, size_t size, int *rate)
{
    if (size < 128 || size > AUDIO_MAX_BYTES || !memcmp(data, "RIFF", 4)) return 0;
    if (!memcmp(data + size - 128, "TAG", 3)) size -= 128;
    /* Require at least 64 bytes after a 6-byte header and 32-byte side info.
     * Eight preceding packets cover the 511-byte reservoir. Four more warm
     * the overlap and synthesis filters. */
    const unsigned minBytes = 102;
    CompressedStream *mp3 = malloc(sizeof(*mp3) + size / minBytes * sizeof(unsigned));
    if (!mp3) return 0;
    mp3dec_init(&mp3->decoder);
    size_t pos = 0, frames = 0;
    unsigned packets = 0;
    int channels = 0, hz = 0;
    while (pos < size) {
        mp3dec_frame_info_t info;
        int n = mp3dec_decode_frame(&mp3->decoder, data + pos, (int)(size - pos), NULL, &info);
        if (n <= 0 || info.layer != 3 || info.frame_bytes - info.frame_offset < (int)minBytes ||
            (size_t)info.frame_bytes > size - pos) goto fallback;
        if (!packets) {
            channels = info.channels;
            hz = info.hz;
            mp3->samplesPerFrame = n;
        }
        if ((packets && info.frame_offset) || channels != info.channels || hz != info.hz ||
            n != mp3->samplesPerFrame || frames + n > AUDIO_MAX_BYTES / sizeof(float) / channels)
            goto fallback;
        mp3->offsets[packets++] = pos + info.frame_offset;
        pos += info.frame_bytes;
        frames += n;
    }
    if (frames <= STREAM_FRAMES) goto fallback;
    stream->ring = malloc(STREAM_FRAMES * channels * sizeof(float));
    if (!stream->ring) goto fallback;
    mp3->bytes = size;
    stream->mp3 = mp3;
    stream->encoded = data;
    stream->channels = channels;
    stream->length = frames;
    if (FillStreamWindow(stream, 0, 4095)) {
        *rate = hz;
        return 1;
    }
    stream->mp3 = NULL;
    stream->encoded = NULL;
    free(stream->ring);
    stream->ring = NULL;
    stream->first = stream->end = 0;
fallback:
    free(mp3);
    return 0;
}
