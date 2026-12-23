/* A jump in a recording looks the message codes up in a table. Every message must come out as the bit by bit
 * way gives it: the same bytes and count, for real packing, noise, cut and overlong input, and without reading
 * or writing outside (each input lies in a block of its own size). */
#undef NDEBUG
#include "tools/demofacts/engine_parts.c"
#include "PC/qcommon/net_hardening.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>

extern int msg_unpackByTable;
extern int MSG_ReadBitsCompress(byte *from, byte *to, int size);
extern int MSG_WriteBitsCompress(byte *from, byte *to, int size);
extern void MSG_Init(msg_t *buf, byte *data, int length);

static byte walked[MAX_MSG_DECOMPRESS_BYTES], looked[MAX_MSG_DECOMPRESS_BYTES];

static int compare(const byte *data, int size)
{
    byte *own = malloc((size_t)size + !size);
    int a, b;

    memcpy(own, data, (size_t)size);
    memset(walked, 0xaa, sizeof(walked));
    memset(looked, 0xaa, sizeof(looked));
    msg_unpackByTable = 0;
    a = MSG_ReadBitsCompress(own, walked, size);
    msg_unpackByTable = 1;
    b = MSG_ReadBitsCompress(own, looked, size);
    msg_unpackByTable = 0;
    free(own);
    assert(a == b && !memcmp(walked, looked, sizeof(walked)));
    return a;
}

int main(void)
{
    static byte plain[MAX_MSGLEN], packed[MAX_MSGLEN * 4];
    unsigned int state = 1;
    int most = 0, filled = 0;
    msg_t message;

    MSG_Init(&message, plain, sizeof(plain)); /* the codes */
    for (int run = 0; run < 60000; ++run) {
        const int size = run % 50 ? run % 700 : (int)(run % MAX_MSGLEN);
        const int kind = run % 5;
        int length;

        for (int i = 0; i < size; ++i) {
            state = state * 1103515245u + 12345u;
            /* mostly zeros as in a snapshot; every byte alike, the rare long codes too; noise */
            plain[i] = kind == 0 && (state >> 20) % 4 ? 0 : kind == 1 ? (byte)run : (byte)(state >> 16);
        }
        if (kind < 3) {
            length = MSG_WriteBitsCompress(plain, packed, size);
            most = compare(packed, length) > most ? length : most;
            assert(length < 8 || compare(packed, length - (int)(state % 8)) >= 0);
        } else {
            compare(plain, size);
        }
    }
    /* Input that would unpack past the end of every buffer. */
    memset(plain, 0, sizeof(plain));
    for (int value = 0; value < 256; ++value) {
        memset(plain, value, sizeof(plain));
        filled |= compare(plain, MAX_MSGLEN) == MAX_MSG_DECOMPRESS_BYTES;
    }
    assert(filled);
    printf("unpacking by table: ok, longest %i\n", most);
    return 0;
}
