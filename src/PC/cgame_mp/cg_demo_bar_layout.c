/* See cg_demo_bar_layout.h. */
#include "cg_demo_bar_layout.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#define BAR_EDGE 54.0f /* from the side of the screen to the time line */
#define BAR_MAP_GAP 12.0f
#define BAR_SIDE 16.0f
#define BAR_ROW 22.0f
#define BAR_TEXT 11.0f
#define BAR_NAME_MOST 112.0f

static int DemoBar_AtLeast(float value, int least)
{
    const int rounded = (int)lroundf(value);
    return rounded < least ? least : rounded;
}

float DemoBar_X(const barLayout_t *bar, int64_t time)
{
    const demoFacts_t *facts = bar->facts;
    int part = 0;
    int64_t start, end;

    if (!facts || bar->length <= 0)
        return bar->parts[0].x0;
    while (part + 1 < bar->partCount && time >= facts->parts[part + 1].start)
        ++part;
    start = facts->parts[part].start;
    end = facts->parts[part].end;
    if (time <= start || end <= start)
        return bar->parts[part].x0;
    if (time >= end)
        return bar->parts[part].x1;
    return bar->parts[part].x0 +
           (bar->parts[part].x1 - bar->parts[part].x0) * (float)((double)(time - start) / (double)(end - start));
}

int64_t DemoBar_TimeAt(const barLayout_t *bar, float x)
{
    const demoFacts_t *facts = bar->facts;
    int part = 0;
    const barSpan_t *span;

    if (!facts || bar->length <= 0)
        return 0;
    /* Between two maps the nearer one counts. */
    while (part + 1 < bar->partCount && x > (bar->parts[part].x1 + bar->parts[part + 1].x0) * 0.5f)
        ++part;
    span = &bar->parts[part];
    const int64_t start = facts->parts[part].start, end = facts->parts[part].end;
    if (x <= span->x0 || span->x1 <= span->x0)
        return start;
    /* The end of one map is the start of the next: stay on the one that was meant. */
    if (x >= span->x1)
        return end > start && part + 1 < bar->partCount ? end - 1 : end;
    return start + (int64_t)((double)(x - span->x0) / (double)(span->x1 - span->x0) * (double)(end - start));
}

int DemoBar_RoundAt(const demoFacts_t *facts, int64_t time)
{
    if (!facts)
        return -1;
    for (int i = facts->roundCount - 1; i >= 0; --i) {
        if (time >= facts->rounds[i].start)
            return time < facts->rounds[i].until ? i : -1;
    }
    return -1;
}

int DemoBar_RoundNumber(const demoFacts_t *facts, int round)
{
    int number = 1;
    while (round > 0 && facts->rounds[round - 1].part == facts->rounds[round].part) {
        --round;
        ++number;
    }
    return number;
}

/* The kills between two gaps, from pixel `low` to `high`. Each keeps a mark or joins one: a mark that would
 * touch a gap is moved, and one that would leave fewer than two free pixels joins the mark before it. */
static int DemoBar_MarkCell(barLayout_t *bar, int part, int kill, int low, int high, float until)
{
    const demoFacts_t *facts = bar->facts;
    const int near = DemoBar_AtLeast(ceilf(1.6f * bar->unitX), bar->markWidth + 2);
    const int first = bar->markCount;

    if (high < low)
        low = high = (low + high) / 2;
    for (; kill < facts->killCount && facts->kills[kill].part == part; ++kill) {
        const float at = DemoBar_X(bar, facts->kills[kill].time);
        int x = (int)lroundf(at - bar->markWidth * 0.5f);
        barMark_t *last = bar->markCount > first ? &bar->marks[bar->markCount - 1] : NULL;

        if (at >= until)
            break;
        x = x < low ? low : x > high ? high : x;
        if (last && (x - last->x < near || bar->markCount == BAR_MARKS)) {
            ++last->count;
            continue;
        }
        if (bar->markCount == BAR_MARKS) {
            ++bar->marks[BAR_MARKS - 1].count;
            continue;
        }
        bar->marks[bar->markCount++] = (barMark_t){ .x = x, .kill = kill, .count = 1 };
    }
    return kill;
}

static void DemoBar_PlaceMarks(barLayout_t *bar)
{
    const demoFacts_t *facts = bar->facts;
    int round = 0, kill = 0;

    for (int part = 0; part < bar->partCount; ++part) {
        const int inset = DemoBar_AtLeast(1.5f * bar->unitX, 2);
        const int left = (int)ceilf(bar->parts[part].x0) + inset;
        const int right = (int)floorf(bar->parts[part].x1) - inset - bar->markWidth;
        int low = left;

        for (; round < facts->roundCount && facts->rounds[round].part <= part; ++round) {
            const float at = DemoBar_X(bar, facts->rounds[round].start);
            const int gap = (int)lroundf(at - bar->gapWidth * 0.5f);

            /* No room for a round, or for a mark in it, between this gap and the one before or an end. */
            if (gap < low + bar->markWidth + 1 || gap + bar->gapWidth > right || bar->gapCount == BAR_GAPS)
                continue;
            kill = DemoBar_MarkCell(bar, part, kill, low, gap - 1 - bar->markWidth, at);
            bar->gaps[bar->gapCount++] = gap;
            low = gap + bar->gapWidth + 1;
        }
        kill = DemoBar_MarkCell(bar, part, kill, low, right, INFINITY);
    }
}

void DemoBar_LayOut(barLayout_t *bar, int width, int height, float aspect, const demoFacts_t *facts)
{
    float unit, x0, room, between;
    int parts;

    memset(bar, 0, sizeof(*bar));
    if (width < 1)
        width = 1;
    if (height < 1)
        height = 1;
    if (!(aspect > 0.0f))
        aspect = 1.0f;
    /* The menus' layout up to 1080 lines; above that it grows with the square root, so it stays a bar. */
    unit = fminf(height / 480.0f, width * aspect / 640.0f);
    if (height > 1080)
        unit *= sqrtf(1080.0f / height);
    bar->width = width;
    bar->height = height;
    bar->unitX = unit / aspect;
    bar->unitY = unit;

    if (facts && (facts->partCount < 1 || facts->length <= 0))
        facts = NULL;
    bar->facts = facts;
    bar->length = facts ? facts->length : 0;
    parts = facts ? facts->partCount : 1;
    if (parts > DEMO_MAX_PARTS)
        parts = DEMO_MAX_PARTS;
    /* The server was already on its way to the next map: a map without a moment has no place here. */
    while (parts > 1 && facts->parts[parts - 1].end <= facts->parts[parts - 1].start)
        --parts;
    bar->partCount = parts;

    bar->top = height - (parts > 1 ? 84.0f : 74.0f) * unit;
    bar->fadeTop = bar->top - 28.0f * unit;
    bar->lineY = height - 33.0f * unit;
    bar->controlsTop = height - 29.0f * unit;
    bar->numbersTop = bar->top + (parts > 1 ? 17.0f : 7.0f) * unit;
    bar->namesTop = bar->top + 6.0f * unit;
    bar->trackY = bar->top + (parts > 1 ? 32.0f : 22.0f) * unit;
    bar->trackHeight = 8.0f * unit;
    bar->gapWidth = DemoBar_AtLeast(1.8f * bar->unitX, 3);
    bar->markWidth = DemoBar_AtLeast(0.8f * bar->unitX, 1);

    x0 = BAR_EDGE * bar->unitX;
    room = width - 2.0f * x0;
    if (room < 1.0f)
        room = 1.0f;
    between = parts > 1 ? fminf(BAR_MAP_GAP * bar->unitX, room * 0.25f / (parts - 1)) : 0.0f;
    room -= between * (parts - 1);
    for (int i = 0; i < parts; ++i) {
        const float share = facts ? (float)((double)(facts->parts[i].end - facts->parts[i].start) / (double)bar->length) : 1.0f;
        bar->parts[i].x0 = x0;
        bar->parts[i].x1 = x0 + room * fminf(1.0f, fmaxf(0.0f, share));
        x0 = bar->parts[i].x1 + between;
    }
    if (facts)
        DemoBar_PlaceMarks(bar);
}

void DemoBar_PlaceControls(barLayout_t *bar, const char *camera, int following, const char *hudWord, barWidth_t width)
{
    static const struct {
        barControl_t control;
        float width;
    } middle[] = {
        { BAR_ROUND_PREVIOUS, 24.0f }, { BAR_BACK, 32.0f }, { BAR_PLAY, 30.0f }, { BAR_FORWARD, 32.0f }, { BAR_ROUND_NEXT, 24.0f }
    };
    const float ux = bar->unitX, all = bar->width / ux, center = all * 0.5f;
    float x = center - 82.0f, name;

    memset(bar->controls, 0, sizeof(bar->controls));
#define PLACE(which, from, wide) (bar->controls[which] = (barSpan_t){ (from) * ux, ((from) + (wide)) * ux })
    for (unsigned int i = 0; i < sizeof(middle) / sizeof(middle[0]); ++i) {
        PLACE(middle[i].control, x, middle[i].width);
        x += middle[i].width + 5.5f;
    }

    x = BAR_SIDE;
    bar->cameraWord = x * ux;
    const float cameraFrom = x;
    x += width("Camera", BAR_TEXT) + 6.0f;
    if (following) {
        PLACE(BAR_PLAYER_PREVIOUS, x, 7.0f);
        x += 13.0f;
    }
    /* The name takes what is left of the middle, and never more than its place on the board. */
    name = fminf(BAR_NAME_MOST, center - 82.0f - 4.0f - x - (following ? 26.0f : 13.0f));
    name = fminf(fmaxf(name, 0.0f), width(camera, BAR_TEXT));
    bar->cameraName = x * ux;
    bar->cameraNameWidth = name;
    const float nameFrom = x;
    x += name + 6.0f;
    if (following) {
        PLACE(BAR_PLAYER_NEXT, x, 7.0f);
        x += 13.0f;
    }
    bar->cameraArrow = x * ux;
    if (following)
        PLACE(BAR_CAMERA, nameFrom, name);
    else
        PLACE(BAR_CAMERA, cameraFrom, x + 7.0f - cameraFrom);

    x = all - BAR_SIDE;
#define PLACE_LEFT_OF(which, wide) (x -= (wide), PLACE(which, x, wide))
    PLACE_LEFT_OF(BAR_LEAVE, width("Leave", BAR_TEXT));
    x -= 11.0f;
    PLACE_LEFT_OF(BAR_KEYS, width("Keys", BAR_TEXT));
    x -= 11.0f;
    PLACE_LEFT_OF(BAR_HUD, width(hudWord, BAR_TEXT));
    x -= 11.0f;
    PLACE_LEFT_OF(BAR_FASTER, 7.0f);
    x -= 5.0f + 28.0f;
    bar->speed = x * ux;
    bar->speedWidth = 28.0f * ux;
    x -= 5.0f;
    PLACE_LEFT_OF(BAR_SLOWER, 7.0f);
    x -= 11.0f;
    PLACE_LEFT_OF(BAR_STEP, 11.0f);
#undef PLACE_LEFT_OF
#undef PLACE
}

barControl_t DemoBar_ControlAt(const barLayout_t *bar, float x, float y)
{
    const float reach = BAR_REACH * bar->unitX;
    barControl_t found = BAR_NONE;
    float best = reach;

    if (y < bar->lineY || y >= bar->height)
        return BAR_NONE;
    for (int i = BAR_CAMERA; i < BAR_CONTROLS; ++i) {
        const barSpan_t *span = &bar->controls[i];
        if (span->x1 <= span->x0)
            continue;
        const float off = x < span->x0 ? span->x0 - x : x > span->x1 ? x - span->x1 : 0.0f;
        if (off < best || (off == 0.0f && best > 0.0f)) {
            best = off;
            found = (barControl_t)i;
        }
    }
    /* The arrow at the end of the camera's part opens its menu too. */
    if (found == BAR_NONE && x >= bar->cameraArrow - reach * 0.5f && x <= bar->cameraArrow + 7.0f * bar->unitX + reach)
        return BAR_CAMERA;
    return found;
}

int DemoBar_OnTrack(const barLayout_t *bar, float x, float y)
{
    const float reach = 5.0f * bar->unitX;
    return bar->facts && x >= bar->parts[0].x0 - reach && x <= bar->parts[bar->partCount - 1].x1 + reach &&
           y >= bar->trackY - 4.0f * bar->unitY && y < bar->lineY;
}

int DemoBar_KillAt(const barLayout_t *bar, float x)
{
    const float reach = fmaxf(4.0f, 2.2f * bar->unitX);
    float best = INFINITY;
    int kill = -1;

    /* Of all kills under the marks in reach, joined or not, the one nearest to the pointer by time. */
    for (int i = 0; i < bar->markCount; ++i) {
        const barMark_t *mark = &bar->marks[i];
        if (fabsf(mark->x + bar->markWidth * 0.5f - x) > reach)
            continue;
        for (int k = mark->kill; k < mark->kill + mark->count; ++k) {
            const float off = fabsf(DemoBar_X(bar, bar->facts->kills[k].time) - x);
            if (off < best) {
                best = off;
                kill = k;
            }
        }
    }
    return kill;
}

int64_t DemoBar_ClickTime(const barLayout_t *bar, float x)
{
    const int kill = DemoBar_KillAt(bar, x);
    if (kill >= 0) {
        const demoKill_t *entry = &bar->facts->kills[kill];
        const int64_t start = bar->facts->parts[entry->part].start, time = entry->time - BAR_KILL_LEAD_MSEC;
        return time < start ? start : time;
    }
    return DemoBar_TimeAt(bar, x);
}

int DemoBar_TakesKeys(int used, int shown)
{
    return used || shown;
}

barControl_t DemoBar_KeyControl(int key, int shift, int freeCamera)
{
    switch (key) {
    case 0x09:
        return BAR_SCORES;
    case ' ':
        return BAR_PLAY;
    case 0x9c: /* left arrow */
        return shift ? BAR_ROUND_PREVIOUS : BAR_BACK;
    case 0x9d: /* right arrow */
        return shift ? BAR_ROUND_NEXT : BAR_FORWARD;
    case '.':
        return BAR_STEP;
    case '-':
    case 0xc3: /* on the number pad */
        return BAR_SLOWER;
    case '+':
    case '=': /* the key with the plus on most keyboards */
    case 0xc4:
        return BAR_FASTER;
    case 'c':
        return BAR_CAMERA;
    case 'h':
        return BAR_HUD;
    case 0x9a: /* up arrow; in the free camera it may be a movement key */
        return freeCamera ? BAR_NONE : BAR_PLAYER_PREVIOUS;
    case 0x9b:
        return freeCamera ? BAR_NONE : BAR_PLAYER_NEXT;
    default:
        return BAR_NONE;
    }
}

void DemoBar_TimeText(char *out, int size, int64_t time)
{
    const int64_t seconds = time < 0 ? 0 : time / 1000;
    snprintf(out, (size_t)size, "%lld:%02d", (long long)(seconds / 60), (int)(seconds % 60));
}
