/* Test only. Report hashes so no game data is written to the build tree. */
#include "archive.h"
#include "tools/shadergen/sha256.h"
#include <stdio.h>
#include <stdlib.h>

int main(int argc, char **argv)
{
    SpStock stock = {0};
    int ok = argc >= 2 && SpOpenStock(&stock, argv[1]);
    if (ok) {
        char hex[65];
        Sha256_ToHex(stock.identity, hex);
        puts(hex);
        for (int i = 2; i < argc; ++i) {
            const SpMember *member = SpFindMember(&stock, argv[i]);
            unsigned char *data = SpReadMember(member, 192 << 20);
            if (!data) {
                ok = 0;
                break;
            }
            Sha256_Hex(data, member->size, hex);
            free(data);
            puts(hex);
        }
    }
    SpCloseStock(&stock);
    return ok ? 0 : 2;
}
