/* Included by src/platform/macos_audio.c in the browser build (COD2_HOSTED). */
#ifdef __EMSCRIPTEN_PTHREADS__
    /* SDL creates its AudioContext on the page and reads its sample rate on
     * the calling thread. Run device creation on that same page thread. */
    if (!emscripten_is_main_runtime_thread()) {
        WebAudioOpenRequest request = { frequency, bits, channels, flags, NULL };
        em_proxying_queue *queue = em_proxying_queue_create();
        if (!queue || !emscripten_proxy_sync(queue, emscripten_main_runtime_thread_id(), OpenWebAudioOnPage, &request))
            snprintf(last_error, sizeof(last_error), "Could not dispatch Web Audio initialization");
        if (queue)
            em_proxying_queue_destroy(queue);
        return request.result;
    }
#endif
