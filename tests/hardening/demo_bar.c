/* The recording bar's layout: places in real pixels, the marks of the kills, what a point and a key mean. */
#include "PC/cgame_mp/cg_demo_bar_layout.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static demoFacts_t facts;
static demoPart_t parts[DEMO_MAX_PARTS];
static demoRound_t rounds[DEMO_MAX_ROUNDS];
static demoKill_t kills[DEMO_MAX_KILLS];
static barLayout_t bar;

static float text_width(const char *text, float size) { return (float)strlen(text) * size * 0.5f; }

static void begin(void)
{
    memset(&facts, 0, sizeof(facts));
    memset(parts, 0, sizeof(parts));
    facts.parts = parts;
    facts.rounds = rounds;
    facts.kills = kills;
}

/* One more map with rounds of so many seconds; the kills lie as unevenly as in a match. */
static void add_map(int count, const int *seconds, int killsEach)
{
    const int part = facts.partCount++;
    int64_t time = facts.length;

    parts[part].start = time;
    for (int i = 0; i < count; ++i) {
        demoRound_t *round = &rounds[facts.roundCount];
        const int64_t end = time + seconds[i] * 1000;
        *round = (demoRound_t){ .part = part, .start = time, .end = end - 5000, .until = end };
        for (int k = 0; k < killsEach; ++k)
            kills[facts.killCount++] = (demoKill_t){
                .part = part, .round = facts.roundCount,
                .time = time + (int64_t)((end - time - 1) * pow((k + 0.5) / killsEach, 0.5)) };
        ++facts.roundCount;
        time = end;
    }
    parts[part].end = facts.length = time;
}

static void check_marks(void)
{
    int next = 0, gap = 0;

    for (int i = 0; i < bar.markCount; ++i) {
        const barMark_t *mark = &bar.marks[i];
        /* Every kill is in exactly one mark, in order. */
        assert(mark->kill == next && mark->count > 0);
        next += mark->count;
        if (i)
            assert(mark->x - bar.marks[i - 1].x >= bar.markWidth + 2);
        while (gap < bar.gapCount && bar.gaps[gap] + bar.gapWidth <= mark->x)
            ++gap;
        if (gap)
            assert(mark->x >= bar.gaps[gap - 1] + bar.gapWidth + 1);
        if (gap < bar.gapCount)
            assert(mark->x + bar.markWidth + 1 <= bar.gaps[gap]);
    }
    assert(next == facts.killCount);
    for (int i = 1; i < bar.gapCount; ++i)
        assert(bar.gaps[i] > bar.gaps[i - 1] + bar.gapWidth);
}

static void test_shapes(void)
{
    static const int sizes[][2] = { { 640, 480 }, { 1024, 768 }, { 1280, 720 }, { 1440, 900 }, { 1920, 1080 }, { 3440, 1440 },
                                    { 5120, 2880 }, { 480, 800 }, { 1, 1 } };
    static const int thirteen[] = { 98, 121, 74, 133, 88, 109, 142, 81, 97, 115, 69, 94, 69 };

    begin();
    add_map(13, thirteen, 6);
    for (unsigned int i = 0; i < sizeof(sizes) / sizeof(sizes[0]); ++i) {
        const int w = sizes[i][0], h = sizes[i][1];
        DemoBar_LayOut(&bar, w, h, 1.0f, &facts);
        DemoBar_PlaceControls(&bar, "Recording player", 0, "Hide HUD", text_width);
        if (w < 640)
            continue;
        check_marks();
        assert(bar.gapCount == 12);
        assert(bar.gapWidth >= 3 && bar.markWidth >= 1);
        /* The time line takes the width; the bar stays at the bottom. */
        assert(fabsf(bar.parts[0].x0 - (w - bar.parts[0].x1)) < 0.6f);
        assert(fabsf(h - bar.top - 74.0f * bar.unitY) < 0.01f);
        /* The row fits, left part, middle and right part side by side. */
        assert(bar.controls[BAR_CAMERA].x1 < bar.controls[BAR_ROUND_PREVIOUS].x0);
        assert(bar.controls[BAR_ROUND_NEXT].x1 < bar.controls[BAR_STEP].x0);
        assert(bar.controls[BAR_LEAVE].x1 <= w);
    }
    /* 5120 by 2880 has 61% of what plain scaling gives. */
    DemoBar_LayOut(&bar, 5120, 2880, 1.0f, &facts);
    assert(fabsf(bar.unitY / 6.0f - 0.612f) < 0.01f);
    /* Pixels that are not square: the same height, a narrower unit. */
    DemoBar_LayOut(&bar, 1280, 1024, 0.9375f, &facts);
    assert(bar.unitX > bar.unitY);
}

static void test_hardest(void)
{
    static const int many[] = { 98, 121, 74, 133, 88, 109, 142, 81, 97, 115, 69, 94, 102, 88, 131, 76, 119, 93, 84, 126, 71, 108, 99, 87 };

    begin();
    add_map(24, many, 9);
    facts.killCount = 215;
    DemoBar_LayOut(&bar, 640, 480, 1.0f, &facts);
    assert(bar.gapCount == 23);
    check_marks();
    for (int i = 0; i < facts.killCount; ++i) {
        /* Some place beside each kill names it, or one less than two pixels away from it. */
        const float at = DemoBar_X(&bar, kills[i].time);
        float best = 100.0f;
        for (int off = -6; off <= 6; ++off) {
            const int kill = DemoBar_KillAt(&bar, at + off);
            if (kill >= 0)
                best = fminf(best, fabsf(DemoBar_X(&bar, kills[kill].time) - at));
        }
        assert(best < 2.0f);
    }
    for (int i = 0; i < bar.markCount; ++i)
        assert(DemoBar_KillAt(&bar, bar.marks[i].x + 0.5f) >= 0);

    /* More than a screen can hold, and kills all at one moment. */
    begin();
    int one = 1;
    for (int i = 0; i < 60; ++i)
        add_map(1, &one, 300);
    for (int i = 0; i < facts.killCount; ++i)
        kills[i].time = parts[kills[i].part].start;
    DemoBar_LayOut(&bar, 640, 480, 1.0f, &facts);
    int all = 0;
    for (int i = 0; i < bar.markCount; ++i)
        all += bar.marks[i].count;
    assert(all == facts.killCount);
    assert(bar.parts[59].x1 <= 640.0f - 53.0f);

    begin();
    int short_[1000];
    for (int i = 0; i < 1000; ++i)
        short_[i] = 1 + i % 3;
    add_map(1000, short_, 5);
    DemoBar_LayOut(&bar, 5120, 2880, 1.0f, &facts);
    check_marks();
}

static void test_times(void)
{
    static const int first[] = { 98, 121, 74 }, second[] = { 102, 84 }, whole[] = { 902 };

    begin();
    add_map(3, first, 5);
    add_map(2, second, 5);
    DemoBar_LayOut(&bar, 1280, 720, 1.0f, &facts);
    check_marks();
    assert(fabsf(bar.parts[1].x0 - bar.parts[0].x1 - 12.0f * bar.unitX) < 0.01f);
    assert(fabsf(720 - bar.top - 84.0f * bar.unitY) < 0.01f);
    for (int64_t time = 0; time <= facts.length; time += 700) {
        const int64_t back = DemoBar_TimeAt(&bar, DemoBar_X(&bar, time));
        assert(llabs(back - time) < 5);
    }
    assert(DemoBar_TimeAt(&bar, -50.0f) == 0);
    assert(DemoBar_TimeAt(&bar, 5000.0f) == facts.length);
    /* The gap between two maps belongs to the nearer one. */
    assert(DemoBar_TimeAt(&bar, bar.parts[0].x1 + 1.0f) < parts[1].start);
    assert(DemoBar_TimeAt(&bar, bar.parts[1].x0 - 1.0f) == parts[1].start);
    /* A click on a kill goes to two seconds before it, but not to the map before. */
    assert(DemoBar_ClickTime(&bar, (float)bar.marks[0].x) == kills[DemoBar_KillAt(&bar, (float)bar.marks[0].x)].time - 2000);
    kills[15].time = parts[1].start + 100;
    DemoBar_LayOut(&bar, 1280, 720, 1.0f, &facts);
    for (int i = 0; i < bar.markCount; ++i)
        if (bar.marks[i].kill == 15)
            assert(DemoBar_ClickTime(&bar, (float)bar.marks[i].x) == parts[1].start);

    assert(DemoBar_RoundAt(&facts, 0) == 0 && DemoBar_RoundAt(&facts, 98000) == 1);
    assert(DemoBar_RoundAt(&facts, facts.length) == -1);
    assert(DemoBar_RoundNumber(&facts, 2) == 3 && DemoBar_RoundNumber(&facts, 3) == 1);

    /* No rounds, no kills: one stretch. */
    begin();
    add_map(1, whole, 0);
    facts.roundCount = 0;
    DemoBar_LayOut(&bar, 1280, 720, 1.0f, &facts);
    assert(!bar.gapCount && !bar.markCount && DemoBar_KillAt(&bar, 600.0f) == -1);
    assert(DemoBar_OnTrack(&bar, 600.0f, bar.trackY) && !DemoBar_OnTrack(&bar, 600.0f, bar.top));

    /* The next map was announced and never seen. */
    parts[1] = (demoPart_t){ .start = facts.length, .end = facts.length };
    facts.partCount = 2;
    DemoBar_LayOut(&bar, 1280, 720, 1.0f, &facts);
    assert(bar.partCount == 1 && fabsf(720 - bar.top - 74.0f * bar.unitY) < 0.01f);
    facts.partCount = 1;

    /* Not read yet, damaged at the first message, or a single picture. */
    DemoBar_LayOut(&bar, 1280, 720, 1.0f, NULL);
    assert(bar.partCount == 1 && !DemoBar_OnTrack(&bar, 600.0f, bar.trackY) && DemoBar_TimeAt(&bar, 600.0f) == 0);
    facts.length = 0;
    DemoBar_LayOut(&bar, 1280, 720, 1.0f, &facts);
    assert(!bar.facts && DemoBar_X(&bar, 50) == bar.parts[0].x0);
    facts.partCount = 0;
    DemoBar_LayOut(&bar, 1280, 720, 1.0f, &facts);
    assert(!bar.facts);
}

static void test_controls(void)
{
    static const int whole[] = { 902 };

    begin();
    add_map(1, whole, 3);
    for (int following = 0; following < 2; ++following) {
        DemoBar_LayOut(&bar, 640, 480, 1.0f, &facts);
        DemoBar_PlaceControls(&bar, following ? "IRON-LARKS.Quartermaster" : "Recording player", following, "Show HUD", text_width);
        for (int i = BAR_CAMERA; i < BAR_CONTROLS; ++i) {
            const barSpan_t *span = &bar.controls[i];
            const int there = span->x1 > span->x0;
            assert(there == (following || (i != BAR_PLAYER_PREVIOUS && i != BAR_PLAYER_NEXT)));
            if (there)
                assert(DemoBar_ControlAt(&bar, (span->x0 + span->x1) * 0.5f, 465.0f) == (barControl_t)i);
        }
        /* A long name is cut and never reaches the middle. */
        assert(bar.cameraArrow + 7.0f < bar.controls[BAR_ROUND_PREVIOUS].x0);
        assert(DemoBar_ControlAt(&bar, bar.cameraArrow + 3.0f, 465.0f) == BAR_CAMERA);
        assert(DemoBar_ControlAt(&bar, 320.0f, 440.0f) == BAR_NONE);
    }
}

static void test_keys(void)
{
    static const struct {
        int key, shift;
        barControl_t control;
    } table[] = {
        { ' ', 0, BAR_PLAY }, { 0x9c, 0, BAR_BACK }, { 0x9d, 0, BAR_FORWARD }, { 0x9c, 1, BAR_ROUND_PREVIOUS },
        { 0x9d, 1, BAR_ROUND_NEXT }, { '.', 0, BAR_STEP }, { '-', 0, BAR_SLOWER }, { '=', 0, BAR_FASTER },
        { '+', 1, BAR_FASTER }, { 'c', 0, BAR_CAMERA }, { 0x9a, 0, BAR_PLAYER_PREVIOUS }, { 0x9b, 0, BAR_PLAYER_NEXT },
        { 'h', 0, BAR_HUD }, { 0x09, 0, BAR_SCORES },
    };
    int taken = 0;
    char text[16];

    for (unsigned int i = 0; i < sizeof(table) / sizeof(table[0]); ++i)
        assert(DemoBar_KeyControl(table[i].key, table[i].shift, 0) == table[i].control);
    for (int key = 0; key < 256; ++key) {
        taken += DemoBar_KeyControl(key, 0, 0) != BAR_NONE;
        /* Escape, the console, the function keys and the mouse are never the bar's, nor are the camera's keys. */
        if (key == 0x1b || key == '`' || key == '~' || (key >= 0xa7 && key <= 0xb5) || key >= 0xc8 || strchr("wasdeq", key ? key : '*') || key == 0xa0)
            assert(DemoBar_KeyControl(key, 0, 0) == BAR_NONE && DemoBar_KeyControl(key, 1, 1) == BAR_NONE);
    }
    assert(taken == 14);
    assert(DemoBar_KeyControl(' ', 0, 1) == BAR_PLAY && DemoBar_KeyControl('c', 0, 1) == BAR_CAMERA);
    assert(DemoBar_KeyControl(0x9a, 0, 1) == BAR_NONE);
    assert(!DemoBar_TakesKeys(0, 0) && DemoBar_TakesKeys(0, 1) && DemoBar_TakesKeys(1, 0));

    DemoBar_TimeText(text, sizeof(text), 761999);
    assert(!strcmp(text, "12:41"));
    DemoBar_TimeText(text, sizeof(text), 3660000);
    assert(!strcmp(text, "61:00"));
    DemoBar_TimeText(text, sizeof(text), -5);
    assert(!strcmp(text, "0:00"));
}

int main(void)
{
    test_shapes();
    test_hardest();
    test_times();
    test_controls();
    test_keys();
    return 0;
}
