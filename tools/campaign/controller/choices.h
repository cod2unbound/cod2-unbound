#ifndef CAMPAIGN_CHOICES_H
#define CAMPAIGN_CHOICES_H
#include "stages.h"

enum { SP_CHOICES = 27, SP_LABELS = 23, SP_LABEL = 97, SP_SETTINGS = 70 };
typedef struct {
    unsigned target, level;
    char label[SP_LABEL];
} SpChoice;

typedef struct {
    SpChoice choices[SP_CHOICES];
    char labels[SP_LABELS][SP_LABEL];
    /* Each page has two background halves, a default and five level previews. */
    char art[SP_CHAPTERS][8][64];
    unsigned char prompts[10];
} SpChoices;

int SpReadChoices(SpChoices *, const SpStock *, const SpStages *);
int SpButton(const SpChoices *, int stage, int includeBriefing);
void SpSettings(unsigned char *, const SpStages *, const SpProgress *, const SpChoices *);
void SpMenuRows(SpBuffer *, const SpStages *, const SpProgress *, const SpChoices *, int present);
#endif
