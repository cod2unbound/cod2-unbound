#ifndef CAMPAIGN_MESSAGES_H
#define CAMPAIGN_MESSAGES_H
#include "host.h"
#include <stdio.h>
#include <string.h>

/* The on-screen message channels use con_gamemessagetime and
   con_boldgamemessagetime. The miniature console has a separate timer. */
enum { HUD_NOTICE_MS = 5000, HUD_BOLD_MS = 8000 };

/* The console keeps eight lines for each channel. These are transient
   renderer records. Neither a longer subtitle nor its fade may delay
   the sound notification the mission is waiting for. */
typedef struct {
    unsigned start, end;
    int green;
    char text[1024];
} HudLine;

typedef struct {
    HudLine lines[8];
    unsigned next;
} HudLines;

static inline void HudPush(HudLines *q, unsigned now, unsigned duration, const char *text, int green)
{
    if (!text || !*text || !duration) return;
    HudLine *line = q->lines+q->next;
    line->start = now;
    line->end = now+(duration+SP_TICK_MS-1)/SP_TICK_MS;
    line->green = green;
    snprintf(line->text,sizeof(line->text),"%s",text);
    q->next = (q->next+1)%8;
}

static inline float HudLineAlpha(const HudLine *line, unsigned now)
{
    if (now < line->start || now >= line->end) return 0;
    unsigned age = (now-line->start)*SP_TICK_MS, left = (line->end-now)*SP_TICK_MS;
    if (age < 250) return age/250.f;
    if (left < 500) return left/500.f;
    return 1;
}

static inline unsigned HudSubtitleDuration(unsigned ms)
{
    return ms < 3000 ? 3000 : ms;
}

#endif
