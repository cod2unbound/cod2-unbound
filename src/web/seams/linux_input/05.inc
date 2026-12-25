/* Included by src/unix/linux_input.c in the browser build (COD2_HOSTED). */
static unsigned int MacInput_DecodeUTF8(const unsigned char **cursor)
{
    const unsigned char *p = *cursor;
    unsigned int value = *p++;
    int trailing = value < 0x80 ? 0 : ((value & 0xe0) == 0xc0 ? 1 : ((value & 0xf0) == 0xe0 ? 2 : ((value & 0xf8) == 0xf0 ? 3 : -1)));
    if (trailing < 0) { *cursor = p; return 0; }
    value &= trailing == 0 ? 0x7f : ((1u << (6 - trailing)) - 1);
    for (int i = 0; i < trailing; ++i) {
        if ((*p & 0xc0) != 0x80) { *cursor = p; return 0; }
        value = (value << 6) | (*p++ & 0x3f);
    }
    *cursor = p;
    return value;
}
