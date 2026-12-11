/* Included by src/unix/linux_input.c in the browser build (COD2_HOSTED). */
EMSCRIPTEN_KEEPALIVE void cod2_web_input_blur(void)
{
    extern void Key_ClearStates(void);
    Key_ClearStates();
}

EMSCRIPTEN_KEEPALIVE void cod2_web_escape(void)
{
    Sys_QueEvent(0, SE_KEY, 27, 1, 0, NULL);
    Sys_QueEvent(0, SE_KEY, 27, 0, 0, NULL);
}

EMSCRIPTEN_KEEPALIVE void cod2_web_paste_char(int character)
{
    if (character >= 32 && character <= 255 && character != 127)
        Sys_QueEvent(0, SE_CHAR, character, 0, 0, NULL);
}
