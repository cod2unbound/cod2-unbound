/* Included by src/unix/linux_input.c in the browser build (COD2_HOSTED). */
            /* SDL's integer ticks combine small wheel events and split large ones. */
            float motion = ev.wheel.preciseY != 0.0f ? ev.wheel.preciseY : (float)ev.wheel.y;
            float remainder = 0;
            int delta = MacInput_WheelSteps(&remainder, motion);
            if (delta) {
                int key = delta > 0 ? 0xce : 0xcd;
                Sys_QueEvent(0, SE_KEY, key, 1, 0, NULL);
                Sys_QueEvent(0, SE_KEY, key, 0, 0, NULL);
                ++inputEventCount;
            }
