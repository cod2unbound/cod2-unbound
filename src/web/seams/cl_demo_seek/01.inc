/* Included by src/PC/client_mp/cl_demo_seek.c in the browser build (COD2_HOSTED).
 * The first jump needs the list of what is in the recording. The desktop reads it in one piece of up to five
 * seconds. Here the picture and the page's input live on the same thread, so the jump waits and the list is
 * read a slice at a time, with the picture kept and the place it goes to shown. */
static struct {
    int running;
    int time;
    int starting; /* from `demo <name> <time>`: a time outside the recording changes nothing */
    int used;     /* a control had been used before it */
} waitingJump;

/* 1: the jump waits for the list. */
static int CL_DemoJumpLater(int time, int starting)
{
    const int used = cl_demoControl.active;

    waitingJump.running = 0;
    if (CL_DemoReadFacts(FACTS_SLICE_MSEC) || seek.factsFailed)
        return 0;
    waitingJump.running = 1;
    waitingJump.time = time;
    waitingJump.starting = starting;
    waitingJump.used = used;
    seek.from = CL_DemoPosition();
    seek.to = time < 0 ? 0 : time;
    CL_DemoControlStart();
    cl_demoControl.ended = 0;
    cl_demoControl.pendingSteps = 0;
    cl_demoControl.seeking = 1;
    return 1;
}

/* 1: `demo` got a time, and the jump there waits. The text is checked as CL_DemoStartAt does. */
static int CL_DemoStartLater(const char *text)
{
    char *end;
    const long time = strtol(text, &end, 10);

    if (*text < '0' || *text > '9' || *end || clientConnections[0].state < CA_PRIMED)
        return 0;
    return CL_DemoJumpLater(time > INT_MAX ? INT_MAX : (int)time, 1);
}

/* 1: this frame was the list's. */
static int CL_DemoJumpWaits(void)
{
    if (!waitingJump.running)
        return 0;
    if (!CL_DemoReadFacts(NEXT_SLICE_MSEC) && !seek.factsFailed)
        return 1;
    cl_demoControl.seeking = 0;
    if (waitingJump.starting && waitingJump.time >= CL_DemoLength())
        cl_demoControl.active = waitingJump.used;
    else
        CL_DemoSeek(waitingJump.time); /* begins with the next frame */
    return 1;
}
