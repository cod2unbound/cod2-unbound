/* Stream each complete packet to the reference test. No snapshots of
   game assets are written to the build or the profile. */
#include "session.h"
#include "records.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int Send(const SpInstall *game, const SpProfile *p, int stage, int credits)
{
    SpSlot slots[SP_SLOTS] = {0};
    for (unsigned i = 0; i < SP_SLOTS; ++i) slots[i].profile.state = SP_MISSING;
    SpBuffer out = {0};
    int ok = SpPacket(&out, game, p, slots, stage, credits) &&
             printf("%zu\n", out.size) > 0 && fwrite(out.data, 1, out.size, stdout) == out.size;
    SpClear(&out);
    return ok;
}

static int Check(SpInstall *game, const char *home)
{
    SpProfile p = SpProfileAt(game, home);
    if (p.state != SP_MISSING || SpCanContinue(&p) || !Send(game, &p, -1, 0) ||
        SpStartStage(game, home, &p, SP_CREDITS, 3) ||
        !SpStartStage(game, home, &p, 0, 1)) return 0;
    for (int i = 0; i < SP_STAGES; ++i) {
        p = SpProfileAt(game, home);
        if (!SpCanContinue(&p) || p.progress.stage != (unsigned)i || !Send(game, &p, i, 0) ||
            SpCompleteStage(game, home, &p, i, "bogus", 1) ||
            !SpCompleteStage(game, home, &p, i, "-", 1)) return 0;
    }
    if (SpCanContinue(&p) || !Send(game, &p, -1, 0) || !Send(game, &p, SP_CREDITS, 1)) return 0;
    for (unsigned i = 0; i < SP_CHOICES; ++i) {
        unsigned stage = game->menu.choices[i].target;
        for (unsigned skill = 0; skill < 4; ++skill) {
            if (!SpStartStage(game, home, &p, stage, skill)) return 0;
            p = SpProfileAt(game, home);
            if (!SpCanContinue(&p) || p.progress.stage != stage || p.progress.skill != skill || p.tick ||
                !Send(game, &p, -1, 0)) return 0;
        }
    }
    return 1;
}

int main(int argc, char **argv)
{
    SpInstall game = {0};
    unsigned char *source = malloc(4*SP_MIB+1);
    size_t n = source ? fread(source, 1, 4*SP_MIB+1, stdin) : 0;
    int ok = argc == 3 && n && SpInspect(&game, argv[1]) &&
             SpCatalogue(&game.scripts, &game.stock, source, n) && Check(&game, argv[2]);
    SpCloseInstall(&game);
    free(source);
    return ok ? 0 : 2;
}
