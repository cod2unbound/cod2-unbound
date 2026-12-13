#include <assert.h>

enum {
    GL_TEXTURE_MAG_FILTER = 0x2800, GL_TEXTURE_MIN_FILTER = 0x2801,
    GL_TEXTURE_WRAP_S = 0x2802, GL_TEXTURE_WRAP_T = 0x2803,
    LINEAR = 0x2601, MIP_LINEAR = 0x2703, REPEAT = 0x2901, CLAMP = 0x812f
};
#include "../../src/web/texture_state.h"

int main(void)
{
    WebTextureCache cache = { .bound = 7 };
    for (int pass = 0; pass < 2; ++pass) {
        assert(Web_TextureParameterChanged(&cache, GL_TEXTURE_WRAP_S, REPEAT) == !pass);
        assert(Web_TextureParameterChanged(&cache, GL_TEXTURE_WRAP_T, CLAMP) == !pass);
        assert(Web_TextureParameterChanged(&cache, GL_TEXTURE_MIN_FILTER, MIP_LINEAR) == !pass);
        assert(Web_TextureParameterChanged(&cache, GL_TEXTURE_MAG_FILTER, LINEAR) == !pass);
        assert(Web_TextureParameterChanged(&cache, 0x84fe, 4) == !pass);
        assert(Web_TextureParameterChanged(&cache, 0x813d, 3)); /* max mip level */
    }

    /* Another unit overrides the same image for a lightmap pass. */
    cache.bound = 8;
    assert(Web_TextureParameterChanged(&cache, GL_TEXTURE_MIN_FILTER, MIP_LINEAR));
    cache.bound = 7;
    assert(Web_TextureParameterChanged(&cache, GL_TEXTURE_MIN_FILTER, LINEAR));
    assert(!Web_TextureParameterChanged(&cache, GL_TEXTURE_MAG_FILTER, LINEAR));
    assert(Web_TextureParameterChanged(&cache, GL_TEXTURE_MIN_FILTER, MIP_LINEAR));
    assert(Web_TextureParameterChanged(&cache, 0x84fe, 1));
    assert(Web_TextureParameterChanged(&cache, 0x84fe, 0));

    /* Eviction, deletion and reuse must all force a fresh write. */
    cache.bound = 7 + WEB_TEXTURE_SLOTS;
    assert(Web_TextureParameterChanged(&cache, GL_TEXTURE_WRAP_S, REPEAT));
    cache.bound = 7;
    assert(Web_TextureParameterChanged(&cache, GL_TEXTURE_WRAP_S, REPEAT));
    Web_ForgetTexture(&cache, 7);
    assert(!cache.bound);
    cache.bound = 7;
    assert(Web_TextureParameterChanged(&cache, GL_TEXTURE_WRAP_S, REPEAT));
    cache.bound = 8;
    assert(!Web_TextureParameterChanged(&cache, GL_TEXTURE_MIN_FILTER, MIP_LINEAR));
    cache.bound = 0;
    assert(Web_TextureParameterChanged(&cache, GL_TEXTURE_MIN_FILTER, LINEAR));
    cache.bound = 8;
    assert(Web_TextureParameterChanged(&cache, GL_TEXTURE_MIN_FILTER, MIP_LINEAR));
}
