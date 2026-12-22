#ifndef CG_DEMO_BAR_LAYOUT_H
#define CG_DEMO_BAR_LAYOUT_H

/* Where everything of the recording bar stands, in real pixels, and what a point or a key means there.
 * It draws nothing and asks the engine nothing. Sizes are units of the 640 by 480 layout; `unitX` and
 * `unitY` are how many pixels one is. */

#include "PC/qcommon/demo_facts.h"

enum {
    BAR_MARKS = 4096,
    BAR_GAPS = 2048,
    BAR_REACH = 3, /* units around a control that still belong to it */
    BAR_STEP_MSEC = 5000,
    BAR_KILL_LEAD_MSEC = 2000 /* a click on a kill goes to this long before it */
};

typedef enum {
    BAR_NONE,
    BAR_CAMERA,
    BAR_PLAYER_PREVIOUS,
    BAR_PLAYER_NEXT,
    BAR_ROUND_PREVIOUS,
    BAR_BACK,
    BAR_PLAY,
    BAR_FORWARD,
    BAR_ROUND_NEXT,
    BAR_STEP,
    BAR_SLOWER,
    BAR_FASTER,
    BAR_HUD,
    BAR_KEYS,
    BAR_LEAVE,
    BAR_CONTROLS,
    BAR_SCORES = BAR_CONTROLS /* only a key */
} barControl_t;

typedef struct {
    float x0, x1; /* empty: x1 <= x0 */
} barSpan_t;

/* A line on the time line for one kill, or for several that would touch. */
typedef struct {
    int x;
    int kill, count; /* in the facts' list */
} barMark_t;

/* Width of a text in units. */
typedef float (*barWidth_t)(const char *text, float size);

typedef struct {
    int width, height;
    float unitX, unitY;
    float top, fadeTop, lineY, controlsTop; /* of the bar, the fade above it, the pale line, the row of controls */
    float trackY, trackHeight;
    float numbersTop, namesTop;

    int partCount;
    barSpan_t parts[DEMO_MAX_PARTS];
    int64_t length;
    const demoFacts_t *facts;

    int gapWidth, markWidth;
    int gapCount, markCount;
    int gaps[BAR_GAPS]; /* left edge */
    barMark_t marks[BAR_MARKS];

    barSpan_t controls[BAR_CONTROLS];
    float cameraWord, cameraName, cameraNameWidth, cameraArrow, speed, speedWidth;
} barLayout_t;

/* `aspect` is the width of a pixel over its height. `facts` may be NULL: a line without marks. */
void DemoBar_LayOut(barLayout_t *bar, int width, int height, float aspect, const demoFacts_t *facts);
void DemoBar_PlaceControls(barLayout_t *bar, const char *camera, int following, const char *hudWord, barWidth_t width);

float DemoBar_X(const barLayout_t *bar, int64_t time);
int64_t DemoBar_TimeAt(const barLayout_t *bar, float x);
int DemoBar_OnTrack(const barLayout_t *bar, float x, float y);
int DemoBar_KillAt(const barLayout_t *bar, float x);        /* -1: none */
int64_t DemoBar_ClickTime(const barLayout_t *bar, float x); /* where a click on the line goes */
barControl_t DemoBar_ControlAt(const barLayout_t *bar, float x, float y);
int DemoBar_RoundAt(const demoFacts_t *facts, int64_t time);    /* index, -1: none */
int DemoBar_RoundNumber(const demoFacts_t *facts, int round);   /* from 1 on each map */

/* What a key stands for. */
barControl_t DemoBar_KeyControl(int key, int shift, int freeCamera);
/* Until a control has been used, keys work only while the bar is seen. */
int DemoBar_TakesKeys(int used, int shown);

void DemoBar_TimeText(char *out, int size, int64_t time);

#endif
