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
