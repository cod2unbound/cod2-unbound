/* SDL frees its mix buffer before it disconnects the page's audio node.
 * Stop both sources of callbacks on the page before the worker closes
 * the device. A queued event must not reuse it after a sound restart. */
        MAIN_THREAD_EM_ASM({
            const audio = Module['SDL2']?.audio;
            if (audio?.scriptProcessorNode)
                audio.scriptProcessorNode.onaudioprocess = null;
            if (audio?.silenceTimer !== undefined) {
                clearInterval(audio.silenceTimer);
                audio.silenceTimer = undefined;
            }
        });
