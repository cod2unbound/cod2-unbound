/* The game worker frequently holds the mixer for a single setter. Give
 * it a chance to release before discarding an entire SDL buffer. Never
 * block the page on a worker that may itself need the page. */
#ifdef __EMSCRIPTEN_PTHREADS__
    for (unsigned retry = 0; busy == EBUSY && retry < 256; ++retry)
        busy = pthread_mutex_trylock(&audio_mutex);
#endif
