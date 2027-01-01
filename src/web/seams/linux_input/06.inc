/* Included by src/unix/linux_input.c in the browser build (COD2_HOSTED). */
            if (chatShortcut) {
                chatShortcut = 0;
                break;
            }
#if defined(COD2_CODX_147) && COD2_CODX_147
            if (Cod2x_TextEnabled()) {
                for (const unsigned char *p = (const unsigned char *)ev.text.text; *p; ++p)
                    if (*p >= 32 && *p != 127) {
                        Sys_QueEvent(0, SE_CHAR, *p, 0, 0, NULL);
                        ++inputEventCount;
                    }
                break;
            }
#endif
            for (const unsigned char *p = (const unsigned char *)ev.text.text; *p;) {
                unsigned int character = MacInput_DecodeUTF8(&p);
                character = Input_EncodeTextByte(character);
                if (character >= 0x20 && character != 0x7f) {
                    Sys_QueEvent(0, SE_CHAR, (int)character, 0, 0, NULL);
                    ++inputEventCount;
                }
            }
