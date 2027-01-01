#include "stages.h"
#include "tools/shadergen/sha256.h"
#include <stdio.h>

int main(int argc, char **argv)
{
    SpStock stock = {0};
    SpStages levels = {0};
    int ok = argc == 2 && SpOpenStock(&stock, argv[1]) && SpReadStages(&levels, &stock);
    for (unsigned i = 0; ok && i < SP_STAGES; ++i) {
        const SpStage *s = levels.order.stages + i;
        char hex[65];
        SpBuffer packet = {0};
        ok = SpEntities(&packet, levels.maps[i]);
        if (ok) {
            Sha256_Hex(packet.data, packet.size, hex);
            printf("%s %u %u %u %u %s\n", s->name, s->chapter, s->level, s->requires, levels.pages[i], hex);
        }
        SpClear(&packet);
    }
    SpCloseStock(&stock);
    return ok ? 0 : 2;
}
