/* Included by src/unix/linux_input.c in the browser build (COD2_HOSTED). */
        case SDL_USEREVENT:
            if (ev.user.data1 != &pageInputTag) break;
            if (ev.user.code == INPUT_BLUR) {
                extern void Key_ClearStates(void);
                chatShortcut = 0;
                Key_ClearStates();
            } else if (ev.user.code == INPUT_ESCAPE) {
                Sys_QueEvent(0, SE_KEY, 27, 1, 0, NULL);
                Sys_QueEvent(0, SE_KEY, 27, 0, 0, NULL);
                inputEventCount += 2;
            } else {
                int code = ev.user.code;
                if (code < 0) {
                    extern int CL_GetKeyCatchers(void);
                    if (CL_GetKeyCatchers() != 0x10) break;
                    if (code == -13) {
                        Sys_QueEvent(0, SE_KEY, 13, 1, 0, NULL);
                        Sys_QueEvent(0, SE_KEY, 13, 0, 0, NULL);
                        inputEventCount += 2;
                        break;
                    }
                    code = -code;
                }
                int character = Input_EncodeTextByte(code);
                if (character >= 32 && character != 127) {
                    Sys_QueEvent(0, SE_CHAR, character, 0, 0, NULL);
                    ++inputEventCount;
                }
            }
            break;
