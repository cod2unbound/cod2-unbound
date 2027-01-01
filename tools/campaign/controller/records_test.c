/* This test target is never packaged. All records stay in pipes. */
#include "records.h"
#include <stdio.h>
#include <string.h>

int main(int argc, char **argv)
{
    SpStock stock = {0};
    SpBuffer out = {0};
    int ok = argc == 3 && SpOpenStock(&stock, argv[1]);
    if (ok) {
        if (!strcmp(argv[2], "equipment")) ok = SpEquipment(&out, &stock);
        else if (!strcmp(argv[2], "sounds")) ok = SpSounds(&out, &stock);
        else if (!strcmp(argv[2], "events")) ok = SpShock(&out, &stock) && SpRumble(&out, &stock);
        else if (!strcmp(argv[2], "sight")) ok = SpSight(&out, &stock);
        else ok = 0;
    }
    if (ok) ok = !out.failed && (!out.size || fwrite(out.data, 1, out.size, stdout) == out.size);
    SpClear(&out);
    SpCloseStock(&stock);
    return ok ? 0 : 2;
}
