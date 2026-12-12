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

/* Each supported single-byte page maps bytes 128..255 to one UTF-16 unit
 * each. Invert that table once per language change on the calling thread. */
EM_JS(int, WebInput_EncodeByte, (int character, int page), {
    var table = Module['inputCodePage'];
    if (!table || table.page !== page) {
        var decoder = new TextDecoder('windows-' + page);
        var bytes = Uint8Array.from({ length: 128 }, (_, i) => i + 128);
        /* The SDK's Node 22.16 one-shot decoder treats Windows-1252 as Latin-1. */
        var chars = decoder.decode(bytes, { stream: true }) + decoder.decode();
        table = Module['inputCodePage'] = { page: page, chars: chars };
    }
    var index = table.chars.indexOf(String.fromCodePoint(character));
    return index < 0 ? 63 : index + 128;
});

static unsigned int Input_EncodeTextByte(unsigned int character)
{
    extern const dvar_t *loc_language;
    if (character < 128) return character;
    if (character > 0x10ffff) return 0;
    if (character < 160 || character == 0xfffd) return '?';

    /* Follow MacText_EncodeUTF8 for the game's single-byte languages. */
    int language = loc_language ? loc_language->current.integer : 0;
    int page = 1252;
    switch (language) {
    case 6: page = 1251; break;
    case 7: case 14: page = 1250; break;
    case 12: page = 874; break;
    case 8: case 9: case 10: case 11:
        /* Preserve the existing path for double-byte language packs. */
        return character <= 255 ? character : 0;
    }
    return WebInput_EncodeByte(character, page);
}

EMSCRIPTEN_KEEPALIVE void cod2_web_paste_char(int character)
{
    character = Input_EncodeTextByte(character);
    if (character >= 32 && character != 127)
        Sys_QueEvent(0, SE_CHAR, character, 0, 0, NULL);
}
