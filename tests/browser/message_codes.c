/* Print the engine's fixed message codes: one line per byte with the code's length and its bits, first bit lowest.
 * With arguments, undo the disguise of one server message as the engine does. */
#define COD2_RECONCILED 1
#include "PC/qcommon/huffman.c"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void Com_Memset(void *dest, const int val, int count)
{
    memset(dest, val, count);
}

/* The engine's own CL_Netchan_Decode, taken from its source by the test. */
clientConnection_t connection;
static byte *connection_ptr = (byte *)&connection;
#undef clc_ptr
#define clc_ptr ((void *)&connection_ptr)
#undef COD2_NATIVE_TRACE_ENABLED
#define COD2_NATIVE_TRACE_ENABLED() 0
#include "decode.inc"

static int weights[256] = {
#include "weights.inc"
};

int main(int argc, char **argv)
{
    if (argc == 5) {
        /* challenge, sequence, last command, message as hexadecimal text */
        byte data[2048];
        int size = (int)strlen(argv[4]) / 2;
        connection.challenge = atoi(argv[1]);
        connection.serverMessageSequence = atoi(argv[2]);
        strcpy(connection.reliableCommands[connection.reliableAcknowledge & 0x7f], argv[3]);
        for (int i = 0; i < size; ++i) {
            unsigned int value;
            sscanf(argv[4] + 2 * i, "%2x", &value);
            data[i] = (byte)value;
        }
        CL_Netchan_Decode(data, size);
        for (int i = 0; i < size; ++i)
            printf("%02x", data[i]);
        return 0;
    }
    static huffman_t huff;
    Huff_Init(&huff);
    for (int i = 0; i < 256; ++i)
        for (int n = 0; n < weights[i]; ++n)
            Huff_addRef(&huff.compressor, i);
    for (int i = 0; i < 256; ++i) {
        byte code[8] = {0};
        unsigned long long bits = 0;
        int length = 0;
        Huff_offsetTransmit(&huff.compressor, i, code, &length);
        for (int n = 0; n < 8; ++n)
            bits |= (unsigned long long)code[n] << (8 * n);
        printf("%d %llu\n", length, bits);
    }
    return 0;
}
