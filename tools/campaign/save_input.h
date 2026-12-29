#ifndef CAMPAIGN_SAVE_INPUT_H
#define CAMPAIGN_SAVE_INPUT_H
#include "save_capture.h"

/* Record local input before movement, after the player selects a slot.
   Selection is a catalogue ID, never a renderer or engine weapon index.
   Reply is zero, a yes/no button (1/2), or a difficulty button (1..4). */
typedef struct {
    SpInput input;
    uint16_t soundTicks[SP_SOUNDS];
    int selected, reply, committed; /* 0 none, 1 published or restored, 2 staged */
} SpLocalInput;
SpResult SpRecordInput(SpBuffer *, unsigned tick, const SpLocalInput *);
SpResult SpReadInput(const SpBuffer *, unsigned tick, SpLocalInput *);
SpResult SpCheckInputs(const SpSave *);
SpResult SpStageCheckpoint(SpSave *, const SpMission *, const SpPlayer *);
SpResult SpFinishCheckpoint(const char *home, SpSave *, const SpMission *, const SpPlayer *, unsigned *waits);
SpResult SpVerifyCheckpoint(const SpSave *, const SpMission *, const SpPlayer *);
#endif
