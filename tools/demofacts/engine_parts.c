/* The few things around the engine's message code (msg_mp.c, huffman.c) that demofacts needs of the engine. */
#include "common_types.h"
#include <string.h>

const dvar_t *cl_shownet;
unsigned int kbitmask[33];

void Com_Printf(const char *fmt, ...)
{
    (void)fmt; /* the message code prints only for its own debugging */
}

void Com_Memset(void *dest, const int val, int count)
{
    memset(dest, val, (size_t)count);
}

int I_CleanChar(int ch)
{
    return ch;
}

void I_strncpyz(char *dest, const char *src, int destsize)
{
    strncpy(dest, src, (size_t)destsize - 1);
    dest[destsize - 1] = '\0';
}
