#include "status.h"
#include <stdio.h>
#include <stdlib.h>

int main(int argc, char **argv)
{
    SpInstall game = {0};
    SpBuffer out = {0};
    int ok = argc == 2 && SpInspect(&game, argv[1]);
    if (!ok) fprintf(stderr, "Failed to read menus in %u archives.\n", game.stock.packs);
    SpProfile p = {.state = SP_MISSING, .progress.skill = 1};
    for (unsigned n = 0; ok && n <= SP_STAGES + 1; ++n) {
        ok = SpStatus(&out, &game, &p, INT64_C(1750000000123456000));
        if (!ok) fprintf(stderr, "Failed to write status %u, %zu bytes, %u languages.\n", n, out.size, game.stock.languages);
        if (n == 0) p.state = SP_OK;
        else if (n <= SP_STAGES) {
            unsigned i = p.progress.stage;
            if (!SpNext(&game.stages.order, &p.progress, game.stages.order.stages[i].name)) ok = 0;
            p.tick = game.stages.order.stages[p.progress.stage].level ? 20 : 0;
        }
    }
    if (ok) ok = !out.failed && fwrite(out.data, 1, out.size, stdout) == out.size;
    SpClear(&out);
    SpCloseInstall(&game);
    return ok ? 0 : 2;
}
