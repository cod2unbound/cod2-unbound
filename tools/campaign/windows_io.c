/* The worker protocol interleaves length-delimited binary records and
   text. Do not translate line endings or interpret a byte as EOF. */
#include <fcntl.h>
#include <io.h>
#include <stdio.h>
#include <stdlib.h>

__attribute__((constructor)) static void BinaryStreams(void)
{
    if (_setmode(_fileno(stdin), _O_BINARY) < 0 ||
        _setmode(_fileno(stdout), _O_BINARY) < 0)
        exit(2);
}

#ifdef CAMPAIGN_WINDOW
/* Filesystem startup normally asks the multiplayer credential service.
   A private offline campaign neither needs nor stores a network identity. */
#include "win32/win_paths.h"
int Win_ReadCDKey(char key[21])
{
    key[0] = 0;
    return 0;
}

int Win_WriteCDKey(const char key[21])
{
    (void)key;
    return 0;
}
#endif
