#include "probe.h"
#include "save_input.h"
#include <string.h>

/* The caller owns the profile, map identity and event loop. Publication
   and verification share the same finished-tick capture as the probe. */
SpResult SpFinishCheckpoint(const char *home, SpSave *save,
                            const SpMission *mission, const SpPlayer *player, unsigned *waits)
{
    SpBuffer state = {0};
    unsigned n = SpCapture(&state, mission, player);
    SpSave candidate = *save;
    candidate.state = state;
    SpResult r = state.failed ? SP_IO : SpCheckInputs(&candidate);
    if (r == SP_OK)
        r = SpPublish(home, &candidate);
    if (r != SP_OK) {
        SpClear(&state);
        return r;
    }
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
    if (!match)
        return SP_DIVERGED;
    SpCheckpointCommitted();
    return SP_OK;
}
