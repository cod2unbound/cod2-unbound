/* CL_DownloadBlockNumber (src/PC/client_mp/cl_parse_mp.c): the server sends a
 * transfer's 2,048-byte block numbers in 16 bits, and the client must take each
 * one as the block it stands for past 32,768 and 65,536 blocks (64 MB and
 * 128 MB). The original compared the signed 16 bits with its own count and the
 * transfer stopped at block 32,768. */
#include <stdio.h>

#include "download_block_source.h"

static int failures;

#define CHECK(expr)                                                        \
    do {                                                                   \
        if (!(expr)) {                                                     \
            fprintf(stderr, "%s:%d: failed: %s\n", __FILE__, __LINE__, #expr); \
            ++failures;                                                    \
        }                                                                  \
    } while (0)

/* What MSG_ReadShort gives for the server's MSG_WriteShort of block n. */
static int wire(int n)
{
    return (short)(unsigned short)(n & 0xffff);
}

int main(void)
{
    int n;

    /* Every block of a 200 MB transfer, in order, is the block expected. */
    for (n = 1; n < 102400; ++n)
        CHECK(CL_DownloadBlockNumber(wire(n), n) == n);
    /* A block from ahead is ahead (the client asks for the missed one) and a
       repeated block is behind (ignored), at the wraps as well. */
    CHECK(CL_DownloadBlockNumber(wire(32770), 32768) == 32770);
    CHECK(CL_DownloadBlockNumber(wire(32767), 32768) == 32767);
    CHECK(CL_DownloadBlockNumber(wire(65537), 65535) == 65537);
    CHECK(CL_DownloadBlockNumber(wire(65535), 65536) == 65535);
    /* Block 65,535 is not a web redirect (-1) and 65,536 is not a header (0). */
    CHECK(CL_DownloadBlockNumber(wire(65535), 65535) != -1);
    CHECK(CL_DownloadBlockNumber(wire(65536), 65536) != 0);
    /* Early in a transfer the numbers are the server's own. */
    CHECK(CL_DownloadBlockNumber(wire(7), 5) == 7);
    CHECK(CL_DownloadBlockNumber(wire(3), 5) == 3);

    if (failures)
        fprintf(stderr, "download_block: %d failures\n", failures);
    else
        printf("download block numbers: 102,399 blocks in order, wraps at 32,768 and 65,536 pass\n");
    return failures != 0;
}
