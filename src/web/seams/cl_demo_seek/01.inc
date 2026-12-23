/* Included by src/PC/client_mp/cl_demo_seek.c in the browser build (COD2_HOSTED).
 * The first jump needs the list of what is in the recording. The desktop reads it in one piece of up to five
 * seconds. Here the picture and the page's input live on the same thread, so the jump waits and the list is
 * read a slice at a time, with the picture kept. A round or a skip has no place before the list is there. So what
 * was asked is kept, and done in its order then, from the picture that stayed. */
#include "PC/client_mp/cl_box.h"
#include <stdio.h>

enum { ASKED_PLACE, ASKED_START, ASKED_ROUND, ASKED_SKIP, MOST_ASKED = 32 };

static struct {
    int running;
    int used; /* a control had been used before ASKED_START */
    int count;
    struct {
        int what, value;
    } asked[MOST_ASKED];
} waitingJump;

/* 1: it waits for the list. */
static int CL_DemoJumpLater(int what, int value)
{
    if (!waitingJump.running || !cl_demoControl.seeking) { /* else one more, also when the list has just come */
        waitingJump.running = 0;
        if (CL_DemoReadFacts(FACTS_SLICE_MSEC) || seek.factsFailed)
            return 0;
        waitingJump.running = 1;
        waitingJump.count = 0;
    }
    if (what == ASKED_PLACE || what == ASKED_START) {
        waitingJump.count = 0; /* wherever the others led */
        waitingJump.used = cl_demoControl.active;
        seek.to = value < 0 ? 0 : value;
    }
    if (waitingJump.count < MOST_ASKED) {
        waitingJump.asked[waitingJump.count].what = what;
        waitingJump.asked[waitingJump.count++].value = value;
    }
    seek.from = CL_DemoPosition();
    CL_DemoControlStart();
    cl_demoControl.ended = 0;
    cl_demoControl.pendingSteps = 0;
    cl_demoControl.seeking = 1;
    return 1;
}

int CL_DemoSkipLater(int msec)
{
    return CL_DemoJumpLater(ASKED_SKIP, msec);
}

const char *CL_DemoWaitingLine(void)
{
    static char line[64];

    if (!waitingJump.running || !cl_demoControl.seeking || waitingJump.asked[waitingJump.count - 1].what < ASKED_ROUND)
        return NULL;
    snprintf(line, sizeof(line), "Reading the recording %s", CL_BoxEllipsis());
    return line;
}

/* 1: `demo` got a time, and the jump there waits. The text is checked as CL_DemoStartAt does. */
static int CL_DemoStartLater(const char *text)
{
    char *end;
    const long time = strtol(text, &end, 10);

    if (*text < '0' || *text > '9' || *end || clientConnections[0].state < CA_PRIMED)
        return 0;
    return CL_DemoJumpLater(ASKED_START, time > INT_MAX ? INT_MAX : (int)time);
}

/* 1: this frame was the list's. */
static int CL_DemoJumpWaits(void)
{
    if (!waitingJump.running)
        return 0;
    if (!CL_DemoReadFacts(NEXT_SLICE_MSEC) && !seek.factsFailed)
        return 1;
    waitingJump.running = 0;
    cl_demoControl.seeking = 0;
    for (int i = 0; i < waitingJump.count; ++i) {
        const int what = waitingJump.asked[i].what, value = waitingJump.asked[i].value;
        if (what == ASKED_ROUND)
            CL_DemoSeekRound(value);
        else if (what == ASKED_SKIP)
            CL_DemoSeek((cl_demoControl.seeking ? seek.to : CL_DemoPosition()) + value);
        else if (what == ASKED_PLACE || value < CL_DemoLength())
            CL_DemoSeek(value);
        else if (waitingJump.count == 1)
            cl_demoControl.active = waitingJump.used; /* a time outside the recording changes nothing */
    }
    return 1; /* the jump begins with the next frame */
}
