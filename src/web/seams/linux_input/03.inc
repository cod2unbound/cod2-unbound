/* Included by src/unix/linux_input.c in the browser build (COD2_HOSTED). */
            /* SDL already accumulates fractional motion in its integer wheel ticks. */
            int delta = ev.wheel.y;
            int key = delta > 0 ? 0xce : 0xcd;
            for (int i = 0; i < abs(delta) && i < 80; ++i) {
                Sys_QueEvent(0, SE_KEY, key, 1, 0, NULL);
                Sys_QueEvent(0, SE_KEY, key, 0, 0, NULL);
                ++inputEventCount;
            }
