#ifndef CAMPAIGN_CHECKSUM_H
#define CAMPAIGN_CHECKSUM_H
#ifdef __EMSCRIPTEN__
/* Same IEEE CRC-32 as the native zlib envelope, without a port download. */
static inline uint32_t SpChecksum(const unsigned char *bytes, size_t size)
{
    uint32_t table[256];
    for (unsigned i = 0; i < 256; ++i) {
        uint32_t v = i;
        for (int j = 0; j < 8; ++j)
            v = (v >> 1) ^ ((v & 1) ? 0xedb88320u : 0u);
        table[i] = v;
    }
    uint32_t sum = UINT32_MAX;
    for (size_t i = 0; i < size; ++i)
        sum = (sum >> 8) ^ table[(sum ^ bytes[i]) & 255];
    return ~sum;
}
#else
#include <zlib.h>
static inline uint32_t SpChecksum(const unsigned char *bytes, size_t size)
{
    return crc32(0, bytes, size);
}
#endif
#endif
