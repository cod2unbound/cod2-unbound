#include "choices.h"
#include <stdio.h>
#include <stdlib.h>

int main(int argc, char **argv)
{
    SpStock stock = {0};
    SpStages stages = {0};
    SpChoices menu = {0};
    int ok = argc == 2 && SpOpenStock(&stock, argv[1]) &&
             SpReadStages(&stages, &stock) && SpReadChoices(&menu, &stock, &stages);
    SpProgress p = {.skill = 1};
    for (unsigned n = 0; ok && n <= SP_STAGES; ++n) {
        SpBuffer rows = {0};
        unsigned char settings[SP_SETTINGS];
        SpMenuRows(&rows, &stages, &p, &menu, n != 0);
        SpSettings(settings, &stages.order, &p, stages.pages, menu.prompts);
        if (rows.failed || fwrite(rows.data, 1, rows.size, stdout) != rows.size ||
            fwrite(settings, 1, sizeof(settings), stdout) != sizeof(settings)) ok = 0;
        SpClear(&rows);
        if (n < SP_STAGES && !SpNext(&stages.order, &p, stages.order.stages[p.stage].name)) ok = 0;
    }
    SpCloseStock(&stock);
    return ok ? 0 : 2;
}
