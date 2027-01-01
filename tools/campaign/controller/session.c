/* The controller owns no progress format. Use the same decoder, unlock
   rules and atomic save publication as the client and progress probe. */
#include "session.h"
#include "records.h"
#include <inttypes.h>
#include <string.h>

int SpInspect(SpInstall *game, const char *main)
{
    return SpOpenStock(&game->stock, main) && SpReadStages(&game->stages, &game->stock) &&
           SpReadChoices(&game->menu, &game->stock, &game->stages);
}

void SpCloseInstall(SpInstall *game)
{
    SpClear(&game->scripts);
    SpCloseStock(&game->stock);
}

SpProfile SpProfileAt(const SpInstall *game, const char *home)
{
    SpSave save = {0};
    SpProfile profile = {.progress.skill = 1};
    profile.state = SpReadSave(home, 0, NULL, game->stock.identity, &save);
    if (profile.state == SP_OK)
        profile.state = SpDecodeProgress(&game->stages.order, &save, &profile.progress);
    if (profile.state == SP_OK && save.state.size >= 4) profile.tick = SpWord(save.state.data);
    SpDiscard(&save);
    return profile;
}

int SpUnreadable(SpResult state)
{
    return state == SP_DAMAGED || state == SP_VERSION || state == SP_CONTENT;
}

int SpCanContinue(const SpProfile *profile)
{
    return profile->state == SP_OK && !profile->progress.finished;
}

static int Publish(const SpInstall *game, const char *home, SpProfile *profile, const SpProgress *p)
{
    if (SpStoreProgress(home, &game->stages.order, game->stock.identity, p) != SP_OK) return 0;
    *profile = (SpProfile){.state = SP_OK, .progress = *p};
    return 1;
}

int SpStartStage(const SpInstall *game, const char *home, SpProfile *profile, unsigned stage, unsigned skill)
{
    int archive = SpUnreadable(profile->state);
    if (!archive && profile->state != SP_OK && profile->state != SP_MISSING) return 0;
    SpProgress p = profile->progress;
    if (!SpChoose(&game->stages.order, &p, stage, skill)) return 0;
    if (archive && SpArchiveCurrent(home) != SP_OK) return 0;
    return Publish(game, home, profile, &p);
}

int SpCompleteStage(const SpInstall *game, const char *home, SpProfile *profile, unsigned stage,
                    const char *target, unsigned skill)
{
    if (!SpCanContinue(profile) || stage >= SP_STAGES || skill > 3) return 0;
    const SpOrder *order = &game->stages.order;
    SpProgress p = profile->progress;
    p.skill = skill;
    if (!SpNext(order, &p, order->stages[stage].name)) return 0;
    if (strcmp(target, "-") && strcmp(target, order->stages[p.stage].name) &&
        !(p.stage == SP_VICTORY && !strcmp(target, "credits")) &&
        !(p.finished && !strcmp(target, "training"))) return 0;
    return Publish(game, home, profile, &p);
}

static void Slots(SpBuffer *out, const SpChoices *menu, const SpProfile *p, const SpSlot *slots)
{
    int level = p->state == SP_OK ? SpButton(menu, p->progress.stage, 0) : -1;
    SpFormat(out, "slots %d %u\n", level, p->tick);
    for (unsigned i = 0; i < SP_SLOTS; ++i) {
        const SpProfile *s = &slots[i].profile;
        int button = SpButton(menu, s->progress.stage, 0);
        if (s->state == SP_MISSING) SpFormat(out, "empty\n");
        else if (!SpCanContinue(s) || button < 0 || !s->tick) SpFormat(out, "damaged\n");
        else SpFormat(out, "saved %d %u %" PRId64 "\n", button, s->progress.skill, slots[i].seconds);
    }
}

int SpPacket(SpBuffer *out, const SpInstall *game, const SpProfile *p,
             const SpSlot *slots, int stage, int credits)
{
    const SpStages *stages = &game->stages;
    SpMenuRows(out, stages, &p->progress, &game->menu, p->state == SP_OK);
    if (slots) Slots(out, &game->menu, p, slots);
    if (stage == -1) return !out->failed;
    if (stage < 0 || stage >= SP_STAGES || !game->scripts.size || game->scripts.failed) return 0;
    if (credits ? stage != SP_CREDITS : (!SpCanContinue(p) || p->progress.stage != (unsigned)stage)) return 0;
    const char *name = stages->order.stages[stage].name;
    if (strncmp(name, "movie_", 6) && strncmp(name, "slideshow_", 10)) {
        SpBytes(out, game->stock.identity, SP_CONTENT_BYTES);
        if (!credits) {
            unsigned char settings[SP_SETTINGS];
            SpSettings(settings, stages, &p->progress, &game->menu);
            SpBytes(out, settings, sizeof(settings));
        }
    }
    if (!SpEntities(out, stages->maps[stage])) return 0;
    SpBytes(out, game->scripts.data, game->scripts.size);
    return !out->failed;
}
