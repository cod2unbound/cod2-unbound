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
#if defined(COD2_CODX_147) && COD2_CODX_147
                if (Cod2x_TextEnabled() && code >= 128 && code <= 0x10ffff &&
                    !(code >= 0xd800 && code <= 0xdfff)) {
                    int n = code < 0x800 ? 2 : code < 0x10000 ? 3 : 4;
                    int first = n == 2 ? 0xc0 : n == 3 ? 0xe0 : 0xf0;
                    Sys_QueEvent(0, SE_CHAR, first | (code >> (6 * (n - 1))), 0, 0, NULL);
                    for (int i = n - 2; i >= 0; --i)
                        Sys_QueEvent(0, SE_CHAR, 0x80 | ((code >> (6 * i)) & 63), 0, 0, NULL);
                    inputEventCount += n;
                    break;
                }
#endif
                int character = Input_EncodeTextByte(code);
                if (character >= 32 && character != 127) {
                    Sys_QueEvent(0, SE_CHAR, character, 0, 0, NULL);
                    ++inputEventCount;
                }
            }
            break;
