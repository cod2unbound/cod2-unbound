#ifndef COD2_WEB_TEXTURE_STATE_H
#define COD2_WEB_TEXTURE_STATE_H

#include <string.h>

/* D3D stages 0 and 1 set parameters on the texture itself. The same image
 * can move between units. Only trust a binding until the next unit change. */
enum { WEB_TEXTURE_SLOTS = 256 };
typedef struct {
    unsigned name;
    int wrap_s, wrap_t, min_filter, mag_filter, anisotropy;
} WebTextureState;

typedef struct {
    unsigned bound;
    WebTextureState slots[WEB_TEXTURE_SLOTS];
} WebTextureCache;

static inline void Web_ForgetTexture(WebTextureCache *cache, unsigned name)
{
    if (cache->bound == name)
        cache->bound = 0;
    WebTextureState *slot = &cache->slots[name % WEB_TEXTURE_SLOTS];
    if (slot->name == name)
        slot->name = 0;
}

static inline int Web_TextureParameterChanged(WebTextureCache *cache, unsigned pname, int value)
{
    unsigned name = cache->bound;
    if (!name) {
        /* A write without a known binding may affect any cached image. */
        memset(cache->slots, 0, sizeof(cache->slots));
        return 1;
    }

    WebTextureState *slot = &cache->slots[name % WEB_TEXTURE_SLOTS];
    int *saved;
    switch (pname) {
    case GL_TEXTURE_WRAP_S: saved = &slot->wrap_s; break;
    case GL_TEXTURE_WRAP_T: saved = &slot->wrap_t; break;
    case GL_TEXTURE_MIN_FILTER: saved = &slot->min_filter; break;
    case GL_TEXTURE_MAG_FILTER: saved = &slot->mag_filter; break;
    case 0x84fe: saved = &slot->anisotropy; break; /* GL_TEXTURE_MAX_ANISOTROPY_EXT */
    default: return 1;
    }

    /* All mapped filters, wrap modes and sample counts are positive. */
    if (slot->name != name)
        *slot = (WebTextureState){ .name = name };
    if (value > 0 && *saved == value)
        return 0;
    *saved = value;
    return 1;
}

#endif
