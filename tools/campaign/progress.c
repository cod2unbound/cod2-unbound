#include "progress.h"
#include <string.h>

/* The local archive supplies the recommended order and prerequisites.
   Level zero is a briefing. Only playable levels earn completion credit. */
int SpOrderValid(const SpOrder *order)
{
    const SpStage *s = order->stages;
    for (unsigned i = 0; i < SP_STAGES; ++i) {
        if (!s[i].name[0] || !memchr(s[i].name, 0, SP_MAP_BYTES))
            return 0;
        for (unsigned j = 0; j < i; ++j)
            if (!strcmp(s[j].name, s[i].name))
                return 0;
        if (i >= SP_VICTORY)
            continue;
        if (s[i].chapter >= SP_CHAPTERS || s[i].requires >= (1u << s[i].chapter))
            return 0;
        if (!i) {
            if (s[i].chapter || s[i].level)
                return 0;
        } else if (s[i].chapter == s[i-1].chapter) {
            if (s[i].level != s[i-1].level + 1 || s[i].requires != s[i-1].requires)
                return 0;
        } else if (s[i].chapter != s[i-1].chapter + 1 || s[i].level || !s[i-1].level)
            return 0;
    }
    return s[SP_VICTORY-1].chapter == SP_CHAPTERS-1 && s[SP_VICTORY-1].level;
}

static unsigned Completed(const SpOrder *order, const SpProgress *p)
{
    unsigned mask = (1u << SP_CHAPTERS)-1;
    for (unsigned i = 0; i < SP_VICTORY; ++i) {
        const SpStage *stage = order->stages+i;
        if (stage->level && !p->best[i])
            mask &= ~(1u << stage->chapter);
    }
    return mask;
}

int SpUnlocked(const SpOrder *order, const SpProgress *p, unsigned stage)
{
    if (stage >= SP_STAGES)
        return 0;
    unsigned done = Completed(order, p);
    if (stage >= SP_VICTORY)
        return done == (1u << SP_CHAPTERS)-1;
    const SpStage *s = &order->stages[stage];
    return (done & s->requires) == s->requires && (s->level < 2 || p->best[stage-1]);
}

int SpChoose(const SpOrder *order, SpProgress *p, unsigned stage, unsigned skill)
{
    if (skill > 3 || !SpUnlocked(order, p, stage))
        return 0;
    p->stage = stage;
    p->skill = skill;
    p->finished = 0;
    return 1;
}

int SpNext(const SpOrder *order, SpProgress *p, const char *completed)
{
    unsigned i = p->stage;
    if (i >= SP_STAGES || p->finished || strcmp(order->stages[i].name, completed))
        return 0;
    if (i == SP_CREDITS) {
        p->finished = 1;
        return 1;
    }
    if (i == SP_VICTORY || !order->stages[i].level) {
        ++p->stage;
        return 1;
    }
    if (p->best[i] < p->skill+1)
        p->best[i] = p->skill+1;
    if (i+1 < SP_VICTORY && order->stages[i+1].level) {
        ++p->stage;
        return 1;
    }
    /* Take an unplayed, unlocked successor first. After branching, fill
       the earliest open gap. A full replay has no gaps and stays in order. */
    unsigned done = Completed(order, p);
    p->stage = i+1;
    if (i+1 < SP_VICTORY && SpUnlocked(order, p, i+1) && !p->best[i+2])
        return 1;
    for (unsigned j = 0; j < SP_VICTORY; ++j) {
        const SpStage *next = order->stages+j;
        if (next->level || (done & (1u << next->chapter)) || !SpUnlocked(order, p, j))
            continue;
        unsigned level = j+1;
        while (level < SP_VICTORY && order->stages[level].level && p->best[level])
            ++level;
        p->stage = level == j+1 ? j : level;
        break;
    }
    return 1;
}

/* Validate the requested destination before changing ranks or difficulty.
   The final level queues the victory film even when it asks for credits. */
int SpAdvanceProgress(const SpOrder *order, SpProgress *p, const char *completed, const char *target, unsigned skill)
{
    SpProgress next = *p;
    next.skill = skill;
    if (skill > 3 || !SpNext(order, &next, completed)) return 0;
    if (strcmp(target, "-") && strcmp(target, order->stages[next.stage].name) &&
        !(next.stage == SP_VICTORY && !strcmp(target, "credits")) &&
        !(next.finished && !strcmp(target, "training"))) return 0;
    *p = next;
    return 1;
}

/* Both catalogues supply ten pages and at most five missions per page. */
void SpSettings(unsigned char *out, const SpOrder *order, const SpProgress *p,
                const unsigned *pages, const unsigned char *prompts)
{
    unsigned char best[SP_CHAPTERS];
    memset(best, 5, sizeof(best));
    memset(out, 0, SP_CHAPTERS);
    memset(out + SP_CHAPTERS, '0', 5*SP_CHAPTERS);
    for (unsigned i = 0; i < SP_VICTORY; ++i) {
        unsigned level = order->stages[i].level, page = pages[i]-1;
        if (!level) continue;
        out[SP_CHAPTERS + 5*page + level-1] += p->best[i];
        if (SpUnlocked(order, p, i)) out[page] = level;
        if (best[page] > p->best[i]) best[page] = p->best[i];
    }
    for (unsigned i = 0; i < SP_CHAPTERS; ++i)
        if (best[i] && best[i] <= 4) out[i] = best[i]+9;
    memcpy(out + 6*SP_CHAPTERS, prompts, SP_CHAPTERS);
}

SpResult SpDecodeProgress(const SpOrder *order, const SpSave *save, SpProgress *out)
{
    if (save->progress.size != SP_PROGRESS_BYTES)
        return SP_DAMAGED;
    const unsigned char *b = save->progress.data;
    SpProgress p = {.skill = b[SP_CURRENT_SKILL], .stage = SpWord(b+4), .finished = SpWord(b+8)};
    memcpy(p.best, b+12, SP_STAGES);
    if (SpWord(b) > 3 || (!save->state.size && p.skill != SpWord(b)) ||
        p.skill > 3 || p.finished > 1 || (p.finished && p.stage != SP_CREDITS) ||
        !SpUnlocked(order, &p, p.stage) || strcmp(order->stages[p.stage].name, save->map))
        return SP_DAMAGED;
    for (unsigned i = 0; i < SP_STAGES; ++i)
        if (p.best[i] && (p.best[i] > 4 || i >= SP_VICTORY || !order->stages[i].level ||
                          !SpUnlocked(order, &p, i)))
            return SP_DAMAGED;
    *out = p;
    return SP_OK;
}

SpResult SpStoreProgress(const char *home, const SpOrder *order,
                         const unsigned char *content, const SpProgress *p)
{
    if (p->stage >= SP_STAGES)
        return SP_DAMAGED;
    SpSave save = {0};
    memcpy(save.map, order->stages[p->stage].name, SP_MAP_BYTES);
    memcpy(save.content, content, SP_CONTENT_BYTES);
    SpNumber(&save.progress, p->skill);
    SpNumber(&save.progress, p->stage);
    SpNumber(&save.progress, p->finished);
    SpBytes(&save.progress, p->best, SP_STAGES);
    /* Replay starts at the initial skill. The menu shows the latest choice. */
    unsigned char current = p->skill;
    SpBytes(&save.progress, &current, 1);
    SpProgress check;
    SpResult r = SpDecodeProgress(order, &save, &check);
    if (r == SP_OK)
        r = SpPublish(home, &save);
    SpDiscard(&save);
    return r;
}
