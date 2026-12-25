#pragma once

enum WebArbProgram {
    WEB_ARB_UNKNOWN, WEB_ARB_VERTEX, WEB_ARB_COLOR, WEB_ARB_TEXTURE, WEB_ARB_LIGHTMAP, WEB_ARB_SKY_VERTEX, WEB_ARB_SKY_FRAGMENT
};

enum WebArbProgram web_arb_identify(unsigned int target, const char *source, int length);
