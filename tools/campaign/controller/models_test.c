/* This test target is never packaged. All records stay in pipes. */
#include "records.h"
#include <stdio.h>
#include <string.h>

int main(int argc, char **argv)
{
    SpStock stock = {0};
    SpBuffer out = {0};
    int ok = argc == 2 && SpOpenStock(&stock, argv[1]) && SpModels(&out, &stock);
    if (ok) ok = !out.failed && (!out.size || fwrite(out.data, 1, out.size, stdout) == out.size);
    SpClear(&out);
    SpCloseStock(&stock);
    return ok ? 0 : 2;
}
