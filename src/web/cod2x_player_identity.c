#include "cod2x_player_identity.h"
#include "tools/shadergen/sha256.h"
#include <stdio.h>
#include <string.h>

int Cod2x_WebPlayerIdentity(const char *key, char id[33], int *shortId)
{
    /* Never change this text after the first release: every player would get another identity, and
     * every ban made by it would be void. tools/web/game_messages.py has the same. */
    static const char label[] = "browser player identity 1\n";
    unsigned char digest[32];
    char normal[16];
    size_t used = 0;
    Sha256 hash;

    id[0] = '\0';
    *shortId = 0;
    for (; key && *key; ++key) {
        char c = *key;
        if (c == ' ')
            continue;
        if (c >= 'a' && c <= 'z')
            c -= 'a' - 'A';
        if (!((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9')) || used == sizeof(normal)) {
            memset(normal, 0, sizeof(normal));
            return 0;
        }
        normal[used++] = c;
    }
    if (used == sizeof(normal)) {
        Sha256_Init(&hash);
        Sha256_Update(&hash, label, sizeof(label) - 1);
        Sha256_Update(&hash, normal, sizeof(normal));
        Sha256_Final(&hash, digest);
        memcpy(id, "c0d2eb", 6);
        for (int i = 0; i < 13; ++i)
            snprintf(id + 6 + 2 * i, 3, "%02x", digest[i]);
        *shortId = (digest[13] & 0x7f) << 24 | digest[14] << 16 | digest[15] << 8 | digest[16];
        if (!*shortId)
            *shortId = 1;
        memset(&hash, 0, sizeof(hash));
    }
    memset(normal, 0, sizeof(normal));
    return id[0] != 0;
}
