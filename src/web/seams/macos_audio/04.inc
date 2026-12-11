/* Included by src/platform/macos_audio.c in the browser build (COD2_HOSTED). */
            stream->ring = stream->decoded;
            stream->decoded = NULL;
            stream->end = UINT64_MAX;
            error = noErr;
