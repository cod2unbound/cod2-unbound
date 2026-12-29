#ifndef CAMPAIGN_SAVE_CAPTURE_H
#define CAMPAIGN_SAVE_CAPTURE_H
#include "player.h"
#include "save_state.h"

/* Call on a completed frame, after SpFreeze has drained the command queue. */
unsigned SpCapture(SpBuffer *, const SpMission *, const SpPlayer *);
#endif
