#ifndef CAMPAIGN_STATUS_H
#define CAMPAIGN_STATUS_H
#include "session.h"
void SpStatusState(SpBuffer *, const char *state);
int SpStatus(SpBuffer *, const SpInstall *, const SpProfile *, int64_t stamp);
#endif
