/* Included by src/platform/macos_audio.c in the browser build (COD2_HOSTED). */
        if (used == stream->bytes && OpenCompressedStream(stream, encoded, used, &stream_rate)) {
            encoded = NULL; /* The stream now owns these bytes. */
            error = noErr;
        } else if (used == stream->bytes &&
                   DecodeFile(encoded, used, &stream->decoded, &length, &stream->channels, &stream_rate) && length) {
            stream->length = length;
            stream->ring = stream->decoded;
            stream->decoded = NULL;
            stream->end = UINT64_MAX;
            error = noErr;
        }
