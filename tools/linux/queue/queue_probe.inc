/* Private Original client. Observe the normal SDL pump, CL_Input and successful
 * Presents without forcing a GPU flush, sleeping the game thread or moving the cap. */
#include <dlfcn.h>
#include <inttypes.h>
#include <stdlib.h>

extern int Dvar_GetInt(const char *);
extern void Cbuf_AddText(const char *);

enum { EVENT_SLOTS = 4096, MAX_FRAMES = 12000, MAX_DRAWS = 16, TEST_MOUSE = 0xC080 };
typedef struct {
    Uint64 arrival;
    Uint32 timestamp;
    int x, y;
} QueueEvent;
typedef struct {
    Uint64 arrival, sample, input, command, view, begin, end;
    int age, events, dx, dy, raw, changed, turned, before, depth;
} QueueFrame;

static QueueEvent inputEvents[EVENT_SLOTS];
static unsigned written, consumed;
static SDL_SpinLock eventLock;
static SDL_atomic_t stopWorker, badEvent;
static SDL_Thread *worker;
static SDL_threadID mainThread;
static Uint32 windowId;
static QueueFrame frames[MAX_FRAMES], frame;
static Uint64 frequency, first, recording;
static int used, finished, physical, stage, width, height, generated;
static float priorX, priorY;
static IDirect3DQuery9 *draws[MAX_DRAWS];
static int oldestDraw, pending;
static _Bool (*windowRelative)(SDL_Window *);

static Uint64 Stamp(void) { return SDL_GetPerformanceCounter(); }

/* SDL may notify the watcher on a producer thread. A watch timestamp and a
 * backend timestamp are different things, especially with XI2's server clock. */
static int ObserveMotion(void *unused, SDL_Event *event)
{
    (void)unused;
    if (event->type == SDL_MOUSEMOTION && event->motion.windowID == windowId) {
        const SDL_MouseMotionEvent *m = &event->motion;
        Uint64 now = Stamp();
        SDL_AtomicLock(&eventLock);
        if (written - consumed == EVENT_SLOTS || (!physical && m->which != TEST_MOUSE)) {
            SDL_AtomicSet(&badEvent, 1);
        } else {
            inputEvents[written++ % EVENT_SLOTS] = (QueueEvent){now, m->timestamp, m->xrel, m->yrel};
        }
        SDL_AtomicUnlock(&eventLock);
    }
    return 1;
}

static int PushMotion(void *unused)
{
    (void)unused;
    unsigned seed = 701;
    /* Software Vulkan can take longer than the ordinary gap between turns.
     * Space out the untimed launch check only, never the laptop trials. */
    unsigned gap = getenv("COD2_QUEUE_SMOKE") ? 950 : 180;
    while (!SDL_AtomicGet(&stopWorker)) {
        seed = 1664525u * seed + 1013904223u;
        SDL_Delay(gap + (seed >> 16) % 121);
        if (SDL_AtomicGet(&stopWorker)) break;
        SDL_Event e = {0};
        e.type = SDL_MOUSEMOTION;
        e.motion.windowID = windowId;
        e.motion.which = TEST_MOUSE;
        e.motion.xrel = (generated & 1) ? -64 : 64;
        e.motion.timestamp = SDL_GetTicks();
        if (SDL_PushEvent(&e) != 1) {
            SDL_AtomicSet(&badEvent, 1);
            break;
        }
        ++generated;
    }
    return 0;
}

void QueueMotion(const SDL_MouseMotionEvent *m, int raw)
{
    if (!recording || finished || m->windowID != windowId) return;
    Uint64 sample = Stamp();
    SDL_AtomicLock(&eventLock);
    QueueEvent event = {0};
    if (written != consumed) event = inputEvents[consumed++ % EVENT_SLOTS];
    SDL_AtomicUnlock(&eventLock);
    if (!event.arrival || event.timestamp != m->timestamp || event.x != m->xrel || event.y != m->yrel ||
        frame.input || (!physical && (frame.events || m->which != TEST_MOUSE))) {
        SDL_AtomicSet(&badEvent, 1);
        return;
    }
    if (!frame.events++) {
        frame.arrival = event.arrival;
        frame.sample = sample;
        frame.age = (Sint32)(SDL_GetTicks() - m->timestamp);
        frame.raw = raw;
    }
    frame.dx += m->xrel;
    frame.dy += m->yrel;
}

static void FinishTest(const char *status)
{
    if (finished) return;
    finished = 1;
    SDL_AtomicSet(&stopWorker, 1);
    if (worker) SDL_WaitThread(worker, NULL);
    if (recording) SDL_DelEventWatch(ObserveMotion, NULL);
    if (SDL_AtomicGet(&badEvent)) status = "unexpected motion or lost event";
    for (int i = 0; i < MAX_DRAWS; ++i)
        if (draws[i]) IDirect3DQuery9_Release(draws[i]);
    FILE *f = fopen("queue.csv", "wx");
    if (f) {
        fprintf(f, "%s,%s,%" PRIu64 ",%d,%d,%d,%d,%d,%d,%d,%d,%d,%d\n",
                status, SDL_GetCurrentVideoDriver(), (uint64_t)frequency, used, width, height,
                Dvar_GetInt("com_maxfps"), Dvar_GetInt("r_swapInterval"), Dvar_GetInt("r_gpuSync"),
                SDL_GetHintBoolean("SDL_MOUSE_RELATIVE_SYSTEM_SCALE", SDL_FALSE),
                SDL_GetHintBoolean("SDL_MOUSE_INTEGER_MODE", SDL_FALSE), physical, generated);
        for (int i = 0; i < used; ++i) {
            const QueueFrame *r = &frames[i];
            fprintf(f, "%" PRIu64 ",%" PRIu64 ",%" PRIu64 ",%" PRIu64 ",%" PRIu64 ",%" PRIu64
                    ",%" PRIu64 ",%d,%d,%d,%d,%d,%d,%d,%d,%d\n",
                    (uint64_t)r->arrival, (uint64_t)r->sample, (uint64_t)r->input, (uint64_t)r->command,
                    (uint64_t)r->view, (uint64_t)r->begin, (uint64_t)r->end, r->age, r->events,
                    r->dx, r->dy, r->raw, r->changed, r->turned, r->before, r->depth);
        }
        fclose(f);
    }
    Cbuf_AddText("quit\n");
}

static void CountDraws(void)
{
    while (pending) {
        HRESULT hr = IDirect3DQuery9_GetData(draws[oldestDraw], NULL, 0, 0);
        if (hr == S_FALSE) break;
        if (hr != S_OK) { FinishTest("query lost"); return; }
        oldestDraw = (oldestDraw + 1) % MAX_DRAWS;
        --pending;
    }
}

void QueueInput(void)
{
    if (finished) return;
    if (!first) {
        first = Stamp();
        frequency = SDL_GetPerformanceFrequency();
        mainThread = SDL_ThreadID();
        physical = getenv("COD2_QUEUE_PHYSICAL") != NULL;
        void *sdl = dlopen("libSDL3.so.0", RTLD_NOLOAD | RTLD_LAZY);
        if (sdl) {
            windowRelative = dlsym(sdl, "SDL_GetWindowRelativeMouseMode");
            SDL_Window *(*byId)(Uint32) = dlsym(sdl, "SDL_GetWindowFromID");
            windowId = SDL_GetWindowID(sdl_gl_window);
            if (!byId || byId(windowId) != sdl_gl_window) windowRelative = NULL;
            dlclose(sdl);
        }
        if (!windowRelative) { FinishTest("SDL window unavailable"); return; }
    }
    Uint64 now = Stamp(), ms = (now - first) * 1000 / frequency;
    int server = Dvar_GetInt("sv_serverid");
    if (!server) { FinishTest("no local server"); return; }
    if (stage < 3 && ms >= (unsigned)(1000 + stage * 1000)) {
        static const char *answers[] = {"4 close", "1 allies", "2 enfield_mp"};
        char cmd[80];
        snprintf(cmd, sizeof(cmd), "cmd mr %d %s\n", server, answers[stage++]);
        Cbuf_AddText(cmd);
    } else if (stage == 3 && ms >= 4300) {
        Cbuf_AddText("setviewpos -299 1001 121 90\ngod\n");
        ++stage;
    }
    if (ms < 8000 || stage != 4) return;
    if (!(SDL_GetWindowFlags(sdl_gl_window) & SDL_WINDOW_INPUT_FOCUS) ||
        !SDL_GetRelativeMouseMode() || !windowRelative(sdl_gl_window)) {
        FinishTest("lost focus or capture"); return;
    }
    if (!recording) {
        recording = now;
        SDL_AddEventWatch(ObserveMotion, NULL);
        if (!physical) {
            worker = SDL_CreateThread(PushMotion, "queue-events", NULL);
            if (!worker) { FinishTest("no producer"); return; }
        }
    }
    if (now - recording >= frequency * 15) { FinishTest("OK"); return; }
    if (used == MAX_FRAMES || mainThread != SDL_ThreadID() || frame.input) {
        FinishTest("unpaired input"); return;
    }
    frame.input = now;
    CountDraws();
    frame.before = pending;
}

void QueueCommand(float before, float after)
{
    if (finished || !frame.input) return;
    frame.command = Stamp();
    frame.changed = frame.dx && (frame.dx > 0 ? after < before : after > before);
}

void QueueView(float x, float y)
{
    if (!finished && frame.input) {
        frame.view = Stamp();
        float turn = priorX * y - priorY * x;
        frame.turned = frame.dx && (frame.dx > 0 ? turn < -0.003f : turn > 0.003f);
    }
    priorX = x;
    priorY = y;
}

void QueueBegin(void *object)
{
    if (finished || !frame.input) return;
    if (!frame.view || frame.begin || SDL_ThreadID() != mainThread) {
        FinishTest("unpaired Present"); return;
    }
    IDirect3DDevice9 *device = object;
    if (!width) {
        IDirect3DSurface9 *surface = NULL;
        D3DSURFACE_DESC info;
        if (FAILED(IDirect3DDevice9_GetBackBuffer(device, 0, 0, D3DBACKBUFFER_TYPE_MONO, &surface))) {
            FinishTest("no backbuffer"); return;
        }
        HRESULT hr = IDirect3DSurface9_GetDesc(surface, &info);
        IDirect3DSurface9_Release(surface);
        if (FAILED(hr)) { FinishTest("no size"); return; }
        width = info.Width;
        height = info.Height;
        for (int i = 0; i < MAX_DRAWS; ++i)
            if (FAILED(IDirect3DDevice9_CreateQuery(device, D3DQUERYTYPE_EVENT, &draws[i]))) {
                FinishTest("no GPU queries"); return;
            }
    }
    CountDraws();
    if (finished) return;
    if (pending == MAX_DRAWS) { FinishTest("query overflow"); return; }
    frame.depth = pending;
    if (FAILED(IDirect3DQuery9_Issue(draws[(oldestDraw + pending) % MAX_DRAWS], D3DISSUE_END))) {
        FinishTest("issue failed"); return;
    }
    ++pending;
    frame.begin = Stamp();
}

void QueueEnd(int ok)
{
    if (finished || !frame.begin) return;
    frame.end = Stamp();
    if (!ok) { FinishTest("Present failed"); return; }
    frames[used++] = frame;
    memset(&frame, 0, sizeof(frame));
}
