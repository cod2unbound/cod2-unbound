/* Fixtures supply the combat source through stdin. */
#include "records.h"
#include <stdio.h>
#include <stdlib.h>

int main(int argc, char **argv)
{
    SpStock stock = {0};
    SpBuffer out = {0};
    unsigned char *fight = malloc(4*SP_MIB + 1);
    size_t size = fight ? fread(fight, 1, 4*SP_MIB + 1, stdin) : 0;
    int ok = argc == 2 && size && !ferror(stdin) && SpOpenStock(&stock, argv[1]) &&
             SpCatalogue(&out, &stock, fight, size);
    if (ok) ok = !out.failed && fwrite(out.data, 1, out.size, stdout) == out.size;
    free(fight);
    SpClear(&out);
    SpCloseStock(&stock);
    return ok ? 0 : 2;
}
