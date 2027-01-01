#ifndef CAMPAIGN_RECORDS_H
#define CAMPAIGN_RECORDS_H
#include "archive.h"
#include "../save.h"

void SpFormat(SpBuffer *, const char *format, ...) __attribute__((format(printf, 2, 3)));
int SpTokenValid(const char *, unsigned limit, const char *extra);
void SpLower(char *);
int SpEquipment(SpBuffer *, const SpStock *);
int SpSounds(SpBuffer *, const SpStock *);
int SpShock(SpBuffer *, const SpStock *);
int SpRumble(SpBuffer *, const SpStock *);
int SpModels(SpBuffer *, const SpStock *);
int SpSight(SpBuffer *, const SpStock *);
int SpCatalogue(SpBuffer *, const SpStock *, const unsigned char *, size_t);
#endif
