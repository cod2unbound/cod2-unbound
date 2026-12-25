#include <emscripten/emscripten.h>
#include <stdlib.h>
#include <string.h>
#include "tools/shadergen/sha256.h"

EMSCRIPTEN_KEEPALIVE Sha256 *cod2_archive_hash_begin(void)
{
    Sha256 *hash = malloc(sizeof(*hash));
    if (hash)
        Sha256_Init(hash);
    return hash;
}

EMSCRIPTEN_KEEPALIVE void cod2_archive_hash_update(Sha256 *hash, const void *bytes, size_t count)
{
    Sha256_Update(hash, bytes, count);
}

/* Passing no expected digest discards an interrupted download. */
EMSCRIPTEN_KEEPALIVE int cod2_archive_hash_end(Sha256 *hash, const char *expected)
{
    int matches = 0;
    if (expected) {
        unsigned char digest[32];
        char hex[65];
        Sha256_Final(hash, digest);
        Sha256_ToHex(digest, hex);
        matches = strcmp(expected, hex) == 0;
    }
    free(hash);
    return matches;
}
