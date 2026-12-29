#include "probe.h"
#include "save_input.h"
#include "progress.h"
#include <string.h>

SpResult SpStageCheckpoint(SpSave *save, const SpMission *m, const SpPlayer *player)
{
    SpClear(&save->staged);
    save->stagedId = 0;
    SpCapture(&save->staged,m,player);
    SpSave candidate = *save;
    candidate.state = save->staged;
    SpResult r = save->staged.failed ? SP_IO : SpCheckInputs(&candidate);
    if (r != SP_OK) return r;
    save->stagedId = m->checkpointId;
    save->stagedSkill = m->display.skill;
    save->stagedInputs = save->inputs.size;
    return SpCheckpointStaged() ? SP_OK : SP_DIVERGED;
}

/* The caller owns the profile, map identity and event loop. Publication
   and verification share the same finished-tick capture as the probe. */
SpResult SpFinishCheckpoint(const char *home, SpSave *save,
                            const SpMission *mission, const SpPlayer *player, unsigned *waits)
{
    SpBuffer state = {0};
    unsigned n = SpCapture(&state, mission, player);
    SpSave candidate = *save;
    candidate.state = state;
    unsigned skill = mission->display.skill;
    /* Keep the running journal intact. Only the publisher sees the earlier
       world state and the input prefix that produced it. */
    int deferred = mission->deferred == 2 &&
                   mission->checkpointTick == mission->world->host->state.tick;
    if (deferred && save->stagedId != mission->checkpointId) {
        SpClear(&state);
        return SP_DIVERGED;
    }
    if (deferred) {
        candidate.state = save->staged;
        candidate.inputs.size = save->stagedInputs;
        skill = save->stagedSkill;
    }
    SpResult r = state.failed ? SP_IO : SpCheckInputs(&candidate);
    unsigned char profile[SP_PROGRESS_BYTES];
    if (r == SP_OK && save->progress.size == SP_PROGRESS_BYTES) {
        if (skill > 3)
            r = SP_DAMAGED;
        memcpy(profile, save->progress.data, sizeof(profile));
        profile[SP_CURRENT_SKILL] = skill;
        candidate.progress.data = profile;
    }
    if (r == SP_OK)
        r = SpPublish(home, &candidate);
    if (r != SP_OK) {
        SpClear(&state);
        return r;
    }
    if (candidate.progress.data == profile)
        save->progress.data[SP_CURRENT_SKILL] = profile[SP_CURRENT_SKILL];
    SpClear(&save->staged);
    save->stagedId = 0;
    SpClear(&save->state);
    save->state = state;
    if (waits)
        *waits = n;
    SpCheckpointCommitted();
    return SP_OK;
}

SpResult SpVerifyCheckpoint(const SpSave *save, const SpMission *mission, const SpPlayer *player)
{
    SpResult r = SpCheckInputs(save);
    if (r != SP_OK)
        return r;
    SpBuffer state = {0};
    SpCapture(&state, mission, player);
    int match = !state.failed && state.size == save->state.size &&
                !memcmp(state.data, save->state.data, state.size);
    SpClear(&state);
    if (save->progress.size == SP_PROGRESS_BYTES &&
        save->progress.data[SP_CURRENT_SKILL] != mission->display.skill)
        return SP_DIVERGED;
    if (!match)
        return SP_DIVERGED;
    SpCheckpointCommitted();
    return SP_OK;
}
