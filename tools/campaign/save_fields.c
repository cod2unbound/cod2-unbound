#include "save_state.h"
#include <string.h>

/* Versioned field order, independent of padding, host pointers or endianness.
   Types without a codec must fail the save, never disappear silently. */
void SpWords(SpBuffer *out, const void *value, unsigned count)
{
    const unsigned char *p = value;
    for (unsigned i = 0; i < count; ++i) {
        uint32_t bits;
        memcpy(&bits, p + 4*i, 4);
        SpNumber(out, bits);
    }
}

void SpFields(SpBuffer *out, const void *object, const SpField *fields, SpNested nested)
{
    static const struct { const char *type; unsigned count; } words[] = {
        {"tick",1}, {"order",1}, {"node",1}, {"mask",1}, {"vec2[2]",4},
        {"f32[4]",4}, {"bits128",4},
        {"u32",1}, {"i32",1}, {"bool",1}, {"f32",1}, {"weapon-id",1},
        {"vec2",2}, {"slot+generation",2}, {"weapon-id[2]",2}, {"vec3",3}, {"vec3[32]",96},
        {"i32[3]",3}, {"i32[4]",4}, {"i32[6]",6}, {"f32[7]",7}, {"i32[128]",128}, {0}
    };
    for (const SpField *f = fields; f->name && !out->failed; ++f) {
        const unsigned char *p = (const unsigned char *)object + f->offset;
        unsigned i = 0;
        while (words[i].type && strcmp(words[i].type, f->type))
            ++i;
        if (words[i].type)
            SpWords(out, p, words[i].count);
        else if (!strcmp(f->type, "string")) {
            const char *s;
            memcpy(&s, p, sizeof(s));
            SpString(out, s);
        } else if (!strncmp(f->type, "string", 6) && f->type[6] >= '1' && f->type[6] <= '9') {
            size_t limit = 0;
            for (const char *q = f->type+6; *q; ++q) {
                if (*q < '0' || *q > '9' || limit > 4096) {
                    out->failed = 1;
                    return;
                }
                limit = limit*10 + *q-'0';
            }
            if (!memchr(p, 0, limit))
                out->failed = 1;
            else
                SpString(out, (const char *)p);
        } else if (!nested || !nested(out, object, f))
            out->failed = 1;
    }
}
