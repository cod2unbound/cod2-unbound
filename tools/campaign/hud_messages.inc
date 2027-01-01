/* Use the campaign tick clock. A paused or reconstructed journal does
   not advance the real-time console while the player is away. */
#include "hud_messages.h"

static HudLines dialogue, notices, bold;
static unsigned printedUntil, announced[SP_OBJECTIVES];

static void WrapMessage(HudLines *q, unsigned now, unsigned ms, const char *text, int width, int green)
{
    char copy[2048];
    snprintf(copy,sizeof(copy),"%s",text);
    for (char *p = copy; *p; ) {
        char *end = p, *space = NULL;
        int n = 0;
        while (*end && *end != '\n') {
            if (*end == ' ') space = end;
            if (n >= width && space) {
                end = space;
                break;
            }
            if (((unsigned char)*end & 0xc0) != 0x80) ++n;
            ++end;
        }
        char saved = *end;
        *end = 0;
        HudPush(q,now,ms,p,green);
        if (!saved) break;
        p = end+1;
    }
}

static void MessageLines(const HudLines *q, unsigned now, float x, float y, int center)
{
    x = center ? cls.vidConfig.width*.5f : x*sy;
    y *= sy;
    for (int i = 0; i < 8; ++i) {
        const HudLine *line = q->lines+(q->next+7-i)%8;
        float alpha = HudLineAlpha(line,now);
        if (!(alpha > 0)) continue;
        const float rgba[4] = {line->green ? .25f : 1,1,line->green ? .25f : 1,alpha};
        float w = center ? cls.vidConfig.width-12*sy : cls.vidConfig.width-x-6*sy;
        GameText(line->text,x,y,12*sy,w,center ? "bold" : "",rgba,center);
        if (getenv("COD2_CAMPAIGN_TRACE") && !(now%20))
            fprintf(stderr,"Notice %u %s x %.1f y %.1f alpha %.2f green %d start %u end %u\n",now,
                    q == &dialogue ? "dialogue" : center ? "bold" : "notice",x,y,alpha,
                    line->green,line->start,line->end);
        y -= (center ? 16 : 12)*sy;
    }
}

void SpSaveNotice(unsigned tick)
{
    if (font) HudPush(&notices,tick,HUD_NOTICE_MS,Local("EXE_GAMESAVED"),0);
}

static const char *ObjectiveTitle(const char *text, const char *argument, char *line, size_t size)
{
    const char *title = Local(text), *slot = strstr(title,"&&1");
    if (!slot || !*argument) return title;
    snprintf(line,size,"%.*s%s%s",(int)(slot-title),title,argument,slot+3);
    return line;
}

static void MessageTick(const SpPresentation *ui, unsigned now, unsigned added)
{
    char line[1024];
    for (int i = 0; i < SP_OBJECTIVES; ++i) {
        const SpObjective *o = ui->objectives+i;
        if (strcmp(o->state,"current") || !*o->notice) continue;
        if (!(added & (1u<<i)) && announced[i] == o->noticeTick) continue;
        announced[i] = o->noticeTick;
        const char *text = ObjectiveTitle(o->notice,o->noticeArgument,line,sizeof(line));
        WrapMessage(&notices,now,HUD_NOTICE_MS,text,78,1);
    }
    if (ui->hintStyle && ui->hintUntil > now && ui->hintUntil != printedUntil) {
        int center = ui->hintStyle == 2;
        const char *text = SpHintText(line,sizeof(line),Local(ui->hint),ui->hintKeys);
        WrapMessage(center ? &bold : &notices,now,center ? HUD_BOLD_MS : HUD_NOTICE_MS,text,center ? 60 : 70,0);
        printedUntil = ui->hintUntil;
    }
}
