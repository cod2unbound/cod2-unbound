#include "location.h"
#include "progress.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Archive names and prerequisites come from the driver, never the profile. */
static int Catalogue(SpOrder *order)
{
    char line[128];
    for (unsigned i = 0; i < SP_STAGES; ++i) {
        SpStage *s = &order->stages[i];
        if (!fgets(line, sizeof(line), stdin) ||
            sscanf(line, "%47[a-z0-9_-] %u %u %u", s->name, &s->chapter, &s->level, &s->requires) != 4)
            return 0;
    }
    return SpOrderValid(order);
}

int main(int argc, char **argv)
{
    const char *home = SpPathEnv("COD2_CAMPAIGN_HOME");
    SpOrder order = {0};
    unsigned char content[SP_CONTENT_BYTES];
    if (argc != 5 || !SpAbsolute(home) || !Catalogue(&order) ||
        fread(content, 1, sizeof(content), stdin) != sizeof(content))
        return 2;
    const char *action = argv[1], *name = argv[2];
    SpSave save = {0};
    SpProgress p = {.skill = 1};
    int recover = !strcmp(action, "recover");
    SpResult r = SpReadSave(home, recover, NULL, content, &save);
    int missing = r == SP_MISSING;
    if (r == SP_OK)
        r = SpDecodeProgress(&order, &save, &p);
    int choose = !strcmp(action, "new") || !strcmp(action, "select");
    int menu = !strcmp(action, "menu");
    int load = !strcmp(action, "prepare_load");
    int unreadable = r == SP_DAMAGED || r == SP_VERSION || r == SP_CONTENT;
    if (unreadable && (menu || choose || load)) {
        /* Do not expose ranks or a resume target from unverified data. */
        if (menu)
            printf("unreadable %s\n", r == SP_VERSION ? "version" : r == SP_CONTENT ? "content" : "damaged");
        SpDiscard(&save);
        p = (SpProgress){.skill = 1};
        missing = 1;
    } else if (!missing && r != SP_OK)
        goto done;
    if (load) {
        r = unreadable ? SpArchiveCurrent(home) : SP_OK;
        goto done;
    }
    if (choose) {
        unsigned i = 0;
        if (!strcmp(action, "select"))
            while (i < SP_STAGES && strcmp(order.stages[i].name, name))
                ++i;
        if (strlen(argv[3]) != 1 || !SpChoose(&order, &p, i, argv[3][0]-'0')) {
            fprintf(stderr, "That mission is locked or the difficulty is unavailable.\n");
            SpDiscard(&save);
            return 2;
        }
    } else if (!strcmp(action, "restart_level")) {
        /* Drop only this level's checkpoint. Keep the chosen skill and
           the best completed ranks when starting it again. */
        if (missing || p.finished) {
            r = SP_MISSING;
            goto done;
        }
    } else if (!strcmp(action, "complete")) {
        /* The final mission queues a film before requesting credits.
           Finishing credits returns to the menu, never to an arbitrary map. */
        const char *target = argv[4];
        /* A training choice may have changed since the last checkpoint. */
        if (strcmp(argv[3], "-")) {
            if (strlen(argv[3]) != 1 || (unsigned)(argv[3][0]-'0') > 3) {
                r = SP_DAMAGED;
                goto done;
            }
            p.skill = argv[3][0]-'0';
        }
        if (missing || !SpNext(&order, &p, name) ||
            (strcmp(target, "-") && strcmp(target, order.stages[p.stage].name) &&
             !(p.stage == SP_VICTORY && !strcmp(target, "credits")) &&
             !(p.finished && !strcmp(target, "training")))) {
            r = SP_MAP;
            goto done;
        }
    } else if (menu || recover || !strcmp(action, "status") || !strcmp(action, "restart") || !strcmp(action, "continue")) {
        if (!menu && strcmp(action, "status") && (missing || p.finished)) {
            r = SP_MISSING;
            goto done;
        }
        printf("profile %s %u %u %u\n", missing ? "-" : save.map, p.skill, p.finished,
               save.state.size >= 4 ? SpWord(save.state.data) : 0);
        for (unsigned i = 0; i < SP_STAGES; ++i)
            printf("stage %s %d %u\n", order.stages[i].name, SpUnlocked(&order, &p, i), p.best[i]);
        r = SP_OK;
        goto done;
    } else {
        SpDiscard(&save);
        return 2;
    }
    if (unreadable && (r = SpArchiveCurrent(home)) != SP_OK)
        goto done;
    r = SpStoreProgress(home, &order, content, &p);
    if (r == SP_OK)
        printf("selected %s %u %u\n", order.stages[p.stage].name, p.skill, p.finished);
done:
    SpDiscard(&save);
    if (r != SP_OK)
        fprintf(stderr, "%s\n", SpMessage(r));
    return r == SP_OK ? 0 : 2;
}
