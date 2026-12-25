    int busy = pthread_mutex_trylock(&mix_mutex);
/* The game worker frequently holds the mixer for a single setter. Give
 * it a chance to release before discarding an entire SDL buffer. Never
 * block the page on a worker that may itself need the page. */
#ifdef __EMSCRIPTEN_PTHREADS__
    for (unsigned retry = 0; busy == EBUSY && retry < 256; ++retry)
        busy = pthread_mutex_trylock(&mix_mutex);
#endif
    if (busy) {
        memset(pcm, 0, frames * channels * sizeof(*pcm));
        RecordOutputStats(frames, 0, 1, 0, 0);
        return 0;
    }
