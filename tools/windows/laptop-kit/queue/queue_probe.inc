/* Private Original 1.3 client only. Event markers cover submitted rendering,
 * not the scanout or the compositor. All callbacks run on the game thread. */
#include <stdint.h>
extern int Dvar_GetInt(const char *);
extern void Cbuf_AddText(const char *);

enum { MARKERS = 16, ROWS = 24000 };
typedef struct {
    int block;
    uint64_t due, sample, command, view, begin, end;
    int before, depth, issued, changed, turned, width, height, focus;
} QueueRow;
static QueueRow rows[ROWS], row;
static IDirect3DQuery9 *markers[MARKERS];
static int oldest, count, used, phase, done, direction, width, height, motion;
static uint64_t hz, origin, due, previous;
static float lastX, lastY;
static unsigned sequence = 701;
static DWORD gameThread;

static uint64_t Now(void)
{
    LARGE_INTEGER tick;
    QueryPerformanceCounter(&tick);
    return tick.QuadPart;
}

static void FinishQueue(const char *result)
{
    if (done) return;
    done = 1;
    FILE *f = fopen("queue.csv", "wb");
    if (f) {
        fprintf(f, "%s,%llu,%d,%d,%d,%d\n", result, (unsigned long long)hz, used,
                Dvar_GetInt("com_maxfps"), Dvar_GetInt("r_fullscreen"), Dvar_GetInt("r_gpuSync"));
        for (int i = 0; i < used; ++i) {
            QueueRow *r = &rows[i];
            fprintf(f, "%d,%llu,%llu,%llu,%llu,%llu,%llu,%d,%d,%d,%d,%d,%d,%d,%d\n",
                    r->block, (unsigned long long)r->due, (unsigned long long)r->sample,
                    (unsigned long long)r->command, (unsigned long long)r->view,
                    (unsigned long long)r->begin, (unsigned long long)r->end,
                    r->before, r->depth, r->issued, r->changed, r->turned, r->width, r->height, r->focus);
        }
        fclose(f);
    }
    for (int i = 0; i < MARKERS; ++i)
        if (markers[i]) IDirect3DQuery9_Release(markers[i]);
    Cbuf_AddText("quit\n");
}

static void Retire(int wait)
{
    uint64_t start = Now();
    while (count) {
        HRESULT hr = IDirect3DQuery9_GetData(markers[oldest], NULL, 0, wait ? D3DGETDATA_FLUSH : 0);
        if (hr == S_FALSE) {
            if (!wait) return;
            if (Now() - start > hz / 2) { FinishQueue("marker timeout"); return; }
            SwitchToThread();
            continue;
        }
        if (hr != S_OK) { FinishQueue("marker lost"); return; }
        oldest = (oldest + 1) % MARKERS;
        --count;
    }
}

void ProbeSync(void)
{
    if (done) return;
    if (!origin) {
        LARGE_INTEGER freq;
        QueryPerformanceFrequency(&freq);
        hz = freq.QuadPart;
        gameThread = GetCurrentThreadId();
        origin = Now();
    }
    uint64_t ms = (Now() - origin) * 1000 / hz;
    int server = Dvar_GetInt("sv_serverid");
    if (!server) { FinishQueue("no local server"); return; }
    if (phase < 3 && ms >= (unsigned)(1000 + phase * 1000)) {
        static const char *answers[] = {"4 close", "1 allies", "2 enfield_mp"};
        char cmd[80];
        snprintf(cmd, sizeof(cmd), "cmd mr %d %s\n", server, answers[phase++]);
        Cbuf_AddText(cmd);
    } else if (phase == 3 && ms >= 4300) {
        Cbuf_AddText("setviewpos -299 1001 121 90\ngod\n");
        ++phase;
    }
    if (ms < 8000) return;
    if (ms >= 48000) { FinishQueue("OK"); return; }
    if (row.sample || used == ROWS || GetCurrentThreadId() != gameThread) {
        FinishQueue("unmatched input"); return;
    }
    row.block = (int)((ms - 8000) / 10000);
    row.focus = sdl_gl_window && (SDL_GetWindowFlags(sdl_gl_window) & SDL_WINDOW_INPUT_FOCUS) != 0;
    Retire(0);
    row.before = count;
    if (row.block == 1 || row.block == 2) Retire(1);
    previous = ms;
}

int ProbeMouse(void)
{
    if (done || previous < 8000) return 0;
    row.sample = Now();
    motion = 0;
    if (!due || row.sample >= due) {
        if (due) {
            row.due = due;
            direction ^= 1;
            motion = direction ? 64 : -64;
        }
        sequence = sequence * 1664525u + 1013904223u;
        due = row.sample + hz * (180 + ((sequence >> 16) % 121)) / 1000;
    }
    return motion;
}

void ProbeCommand(float before, float after)
{
    if (done || !row.sample) return;
    row.command = Now();
    row.changed = motion && (motion > 0 ? after < before : after > before);
}

void ProbeView(float x, float y)
{
    if (done) return;
    if (row.sample) {
        row.view = Now();
        float turn = lastX * y - lastY * x;
        row.turned = motion && (motion > 0 ? turn < -0.003f : turn > 0.003f);
    }
    lastX = x;
    lastY = y;
}

void ProbeBegin(void *object)
{
    if (done || !row.sample) return;
    if (!row.view || row.begin || gameThread != GetCurrentThreadId()) {
        FinishQueue("unmatched Present"); return;
    }
    IDirect3DDevice9 *device = object;
    if (!width) {
        IDirect3DSurface9 *surface = NULL;
        D3DSURFACE_DESC info;
        if (FAILED(IDirect3DDevice9_GetBackBuffer(device, 0, 0, D3DBACKBUFFER_TYPE_MONO, &surface))) {
            FinishQueue("backbuffer missing"); return;
        }
        HRESULT hr = IDirect3DSurface9_GetDesc(surface, &info);
        IDirect3DSurface9_Release(surface);
        if (FAILED(hr)) { FinishQueue("backbuffer size missing"); return; }
        width = info.Width;
        height = info.Height;
        for (int i = 0; i < MARKERS; ++i)
            if (FAILED(IDirect3DDevice9_CreateQuery(device, D3DQUERYTYPE_EVENT, &markers[i]))) {
                FinishQueue("no event queries"); return;
            }
    }
    Retire(0);
    if (done) return;
    if (count == MARKERS) { FinishQueue("marker overflow"); return; }
    row.width = width;
    row.height = height;
    row.depth = count;
    if (FAILED(IDirect3DQuery9_Issue(markers[(oldest + count) % MARKERS], D3DISSUE_END))) {
        FinishQueue("issue failed"); return;
    }
    ++count;
    row.issued = 1;
    row.begin = Now();
}

void ProbeEnd(int ok)
{
    if (done || !row.begin) return;
    row.end = Now();
    if (!ok) { FinishQueue("Present failed"); return; }
    if ((previous - 8000) % 10000 >= 1000) rows[used++] = row;
    memset(&row, 0, sizeof(row));
}
