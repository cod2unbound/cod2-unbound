/* The browser's frame loop. WinMain (src/Mac/Main/mac_main.c) hands over to
 * Host_RunMainLoop instead of running its own loop; the page's clock calls
 * Sys_WebFrame while the tab is hidden. */
#include "common_types.h"
#include "imports.h"
#include "cod2_host.h"
#include "pb_public.h"
#include <SDL2/SDL.h>
#include <emscripten/emscripten.h>
#include <emscripten/threading.h>
#include <emscripten/html5.h>
#include <emscripten/html5_webgl.h>
#include <stdatomic.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdbool.h>
#ifdef __EMSCRIPTEN_PTHREADS__
#include <emscripten/proxying.h>
#endif
#include "web/frame_clock.h"
#include "web/goodbye.h"
#include "web/server_password.h"

extern const char *CL_GetConfigString(int index);
extern char *Info_ValueForKey(const char *s, const char *key);
extern void Com_Frame(void);
extern void Com_Quit_f(void);
extern int Web_TakeHandledConnectionEvent(void);
extern const char *NET_AdrToString(netadr_t a);
extern void Sys_Error(const char *error, ...);
extern void Dvar_SetStringByName(const char *name, const char *value);

void Web_PlayerKeyMenu(int open)
{
    MAIN_THREAD_EM_ASM({ Module['playerKeyMenu'](!!$0); }, open);
}

EMSCRIPTEN_KEEPALIVE int cod2_set_server_password(const char *password)
{
    return Web_KeepServerPassword(password);
}

static atomic_int webFramesRunning;
static double webAnimationTime = -1.0;

static atomic_int webPageHidden;
static int webTimerInterval = -1;
static WebRefreshClock webRefresh;
static atomic_int webDisplayRate;
static int appliedDisplayRate;

/* The relay's address, which this tab's match has too. Zero before the first match. */
static _Atomic uint32_t webMatchAddress;

EMSCRIPTEN_KEEPALIVE void cod2_web_match_address(int a, int b, int c, int d)
{
    const uint8_t ip[4] = {(uint8_t)a, (uint8_t)b, (uint8_t)c, (uint8_t)d};
    uint32_t value;
    memcpy(&value, ip, sizeof(value));
    atomic_store(&webMatchAddress, value);
}

/* Players in other browsers all come from that one address, so a limit per
 * address would take them for one. The relay limits each of them instead. */
int Web_FromMatchAddress(netadr_t from)
{
    uint32_t value;
    memcpy(&value, from.ip, sizeof(value));
    return from.type == NA_IP && value && value == atomic_load(&webMatchAddress);
}

EMSCRIPTEN_KEEPALIVE void Sys_WebSetDisplayRate(int hz)
{
    /* The page can run on a different thread from the renderer. */
    atomic_store(&webDisplayRate, hz);
}

/* Run on the game thread after each renderer initialization and when the
 * page clock changes. The browser only exposes the current cadence. */
void Web_ApplyDisplayRate(void)
{
    extern vidConfig_t vidConfig;
    extern const dvar_t *Dvar_FindVar(const char *name);
    extern void Dvar_UpdateEnumDomain(const dvar_t *dvar, const char **names);
    extern void Dvar_SetString(const dvar_t *dvar, const char *value);
    static char label[24];
    static const char *names[] = {label, NULL};
    const dvar_t *refresh = Dvar_FindVar("r_displayRefresh");
    if (!refresh || refresh->type != 6) return; /* renderer enum */
    appliedDisplayRate = atomic_load(&webDisplayRate);
    vidConfig.displayFrequency = appliedDisplayRate;
    if (appliedDisplayRate > 0) snprintf(label, sizeof(label), "%d Hz", appliedDisplayRate);
    else strcpy(label, "Auto");
    Dvar_UpdateEnumDomain(refresh, names);

    /* A player can move the window with Graphics open, then click Apply. */
    const dvar_t *setting = Dvar_FindVar("ui_r_displayrefresh");
    if (setting) Dvar_SetString(setting, label);
}

EMSCRIPTEN_KEEPALIVE void Sys_WebSetPageHidden(int hidden)
{
    atomic_store(&webPageHidden, hidden);
}

int Host_PageHidden(void)
{
    return atomic_load(&webPageHidden);
}

/* A setTimeout chain eventually gets a 4 ms minimum delay, even when the
 * frame itself took most of the requested period. Start the next timer from
 * a message task. Emscripten still deducts elapsed work from the deadline. */
EM_JS(void, Web_DeferFrameTimer, (), {
    if (typeof MessageChannel !== 'function' || typeof MainLoop === 'undefined' ||
        typeof MainLoop.scheduler !== 'function') return;
    if (!MainLoop.cod2Timer) {
        const channel = new MessageChannel();
        const enqueue = () => channel.port2.postMessage(null);
        channel.port1.onmessage = () => {
            if (MainLoop.scheduler === enqueue) MainLoop.cod2Timer.schedule();
        };
        MainLoop.cod2Timer = { enqueue };
    }
    const timer = MainLoop.cod2Timer;
    timer.schedule = MainLoop.scheduler;
    MainLoop.scheduler = timer.enqueue;
});

/* A worker can submit several frames before the GPU completes the first one.
 * Keep one frame rendering and one queued. Poll only after Com_EventLoop, so a
 * busy GPU cannot prevent input and packet processing. */
static bool trackGameFrame;
static WebFrameHold gameHold;

/* How many frames the chip has finished since the last look, times 16, and how many it still has. */
EM_JS(int, Web_LookAtGameFrames, (int active), {
    const gl = GLctx;
    const queue = gl?.cod2GameFrames;
    if (!queue?.length) return 0;
    let done = 0;
    const now = performance.now();
    while (queue.length) {
        const first = queue[0];
        // Never wait on the CPU. Retire stale fences even on a stalled driver, but not those of a
        // chip that needs 50 ms and more for a frame: there the second one is done after 100.
        if (active && now - first.time < 200 &&
            gl.clientWaitSync(first.sync, 0, 0) === gl.TIMEOUT_EXPIRED) break;
        gl.deleteSync(first.sync);
        queue.shift();
        ++done;
    }
    return done * 16 + queue.length;
});

static int Web_GameFrameReady(int limited)
{
    const int seen = Web_LookAtGameFrames(limited), waiting = seen % 16;
    const double now = emscripten_get_now();
    if (!limited) {
        gameHold = (WebFrameHold){0};
        return 1;
    }
    Web_HoldDone(&gameHold, seen / 16, now);
    return waiting < 2 && Web_HoldOver(&gameHold, waiting, now);
}

EM_JS(int, Web_TrackGameFrame, (), {
    const gl = GLctx;
    if (!gl?.fenceSync || gl.isContextLost()) return 0;
    const sync = gl.fenceSync(gl.SYNC_GPU_COMMANDS_COMPLETE, 0);
    if (!sync) return 0;
    if (!gl.cod2GameFrames) gl.cod2GameFrames = [];
    gl.cod2GameFrames.push({ sync, time: performance.now() });
    gl.flush();
    return 1;
});

int Sys_WebFrameDue(int frameCap, int rawMsec)
{
    static WebFrameClock clock;
    extern const dvar_t *r_swapInterval;
    int interval;
    /* Without a cap the display sets the pace. Keep capped frames on its clock
     * too when it can meet the requested rate. Timers introduce visible jitter at e.g. 30 FPS on a 60 Hz screen. */
    int timer = Web_ExceedsRefresh(&webRefresh, frameCap) && r_swapInterval &&
                !r_swapInterval->current.enabled && !Host_PageHidden();
    /* A timer-driven frame can fall between display refreshes. */
    double now = !timer && webAnimationTime >= 0.0 ? webAnimationTime : EM_ASM_DOUBLE({
        return performance.now();
    });
    if (rawMsec < 0) clock.cap = 0;
    extern const clientConnection_t *clc;
    _Static_assert(CA_ACTIVE == 8, "Web_LimitsQueue names it by number");
    int limited = clc && Web_LimitsQueue(Host_PageHidden(), clc->state, clc->demoplaying);
    int ready = Web_GameFrameReady(limited);
    int due = Web_StepFrame(&clock, frameCap, now, timer, ready, rawMsec > 0, &interval);
    trackGameFrame = limited && due;
    if (due) gameHold.started = emscripten_get_now();
    if (interval != webTimerInterval) {
        int result = interval < 0 ? emscripten_set_main_loop_timing(EM_TIMING_RAF, 1)
                                  : emscripten_set_main_loop_timing(EM_TIMING_SETTIMEOUT, interval);
        if (!result) {
            webTimerInterval = interval;
            if (interval > 0) Web_DeferFrameTimer();
        }
    }
    return due;
}

#ifdef __EMSCRIPTEN_PTHREADS__
static em_proxying_queue *webFrameQueue;
static pthread_t webFrameThread;
static atomic_int webExtraFramePending;

/* Only the game thread owns the host transport and its packet queue.
 * Page notifications are scoped to one match, including late closes. */
static int webHostGeneration;

/* Keep the receive queue and the socket on the thread that runs Com_Frame.
 * The page still owns the tab lifecycle and the separate authorization socket. */
static int webRouteGeneration;
static atomic_int webRouteCommand;
/* The relay's word for the player's place, for the page (leavePlace in game_transport.js). */
static char webRoutePlace[33];

EMSCRIPTEN_KEEPALIVE char *cod2_web_route_place(void)
{
    return webRoutePlace;
}

static void Web_CloseRoute(void *request)
{
    int generation = (int)(intptr_t)request;
    if (!webRouteGeneration || (generation && webRouteGeneration != generation)) return;
    webRouteGeneration = 0;
    EM_ASM({
        Module['workerRoute'].close();
        Module['workerRoute'] = null;
    });
}

EMSCRIPTEN_KEEPALIVE void cod2_web_control_route(int generation, int command)
{
    atomic_store(&webRouteCommand, command);
    if (command < 0 && webFrameQueue)
        emscripten_proxy_async(webFrameQueue, webFrameThread, Web_CloseRoute, (void *)(intptr_t)generation);
}

EMSCRIPTEN_KEEPALIVE void cod2_web_route_event(int generation, int state)
{
    if (generation == webRouteGeneration)
        MAIN_THREAD_EM_ASM({ Module['gameTransport'].routeState($0, $1); }, generation, state);
}

int Web_RouteOnGameThread(void)
{
    return webRouteGeneration && atomic_load(&webRouteCommand) >= 0;
}

int Web_UseWorkerRoute(void)
{
    if (!webFrameQueue || webHostGeneration) return 0;
    if (webRouteGeneration && !Web_RouteOnGameThread()) Web_CloseRoute(NULL);
    if (!webRouteGeneration) {
        if (!EM_ASM_INT({
            return typeof WebSocket === 'function' && typeof globalThis.CoD2GameTransport === 'function';
        })) return 0;
        char url[2048];
        atomic_store(&webRouteCommand, 0);
        webRouteGeneration = MAIN_THREAD_EM_ASM_INT({
            const page = Module['gameTransport'];
            const address = page?.routeURL?.href;
            if (!address || lengthBytesUTF8(address) >= $1) return 0;
            stringToUTF8(address, $0, $1);
            return page.delegateRoute(Module._cod2_web_control_route);
        }, url, sizeof(url));
        if (!webRouteGeneration) return 0;
        EM_ASM({
            const id = $1;
            const route = Module['workerRoute'] = new globalThis.CoD2GameTransport();
            route.configureRuntime(UTF8ToString($0), Module);
            route.onPacket = Module._cod2_web_route_packet;
            route.onPlace = word => stringToUTF8(word, Module._cod2_web_route_place(), 33);
            route.onRouteOpen = files => Module._cod2_web_route_event(id, files ? 2 : 1);
            route.onDisconnect = () => Module._cod2_web_route_event(id, route.endState);
        }, url, webRouteGeneration);
    }
    return 1;
}

int Web_RouteSuspended(void)
{
    return atomic_load(&webRouteCommand) != 0;
}

int Web_HostOnGameThread(void)
{
    return webHostGeneration != 0;
}

static void Web_CloseHost(void *request)
{
    int generation = (int)(intptr_t)request;
    if (!webHostGeneration || (generation && webHostGeneration != generation)) return;
    webHostGeneration = 0;
    EM_ASM({
        Module['workerHost'].close();
        Module['workerHost'] = null;
    });
}

EMSCRIPTEN_KEEPALIVE void cod2_web_stop_host(int generation)
{
    if (webFrameQueue && generation)
        emscripten_proxy_async(webFrameQueue, webFrameThread, Web_CloseHost, (void *)(intptr_t)generation);
}

EMSCRIPTEN_KEEPALIVE void cod2_web_host_event(int generation, int state)
{
    if (generation == webHostGeneration)
        MAIN_THREAD_EM_ASM({ Module['hostRelayState']($0, $1); }, generation, state);
}
#endif

static void Web_LocalServerState(int hosting)
{
#ifdef __EMSCRIPTEN_PTHREADS__
    Web_CloseHost(NULL);
    if (hosting && webFrameQueue && EM_ASM_INT({
        return typeof WebSocket === 'function' && typeof globalThis.CoD2GameTransport === 'function';
    })) {
        char url[2048];
        webHostGeneration = MAIN_THREAD_EM_ASM_INT({
            var id = 0;
            Module['localServerState'](true, (address, generation) => {
                if (lengthBytesUTF8(address) >= $1) return false;
                stringToUTF8(address, $0, $1);
                id = generation;
                return true;
            });
            return id;
        }, url, sizeof(url));
        if (webHostGeneration) {
            Web_CloseRoute(NULL);
            EM_ASM({
                var id = $1;
                var host = Module['workerHost'] = new globalThis.CoD2GameTransport();
                host.onPacket = Module._cod2_web_packet_ready;
                host.host(new URL(UTF8ToString($0))).then(() => {
                    host.onDisconnect = () => Module._cod2_web_host_event(id, 0);
                    Module._cod2_web_host_event(id, 1);
                }, () => Module._cod2_web_host_event(id, -1));
            }, url, webHostGeneration);
        }
        return;
    }
#endif
    MAIN_THREAD_EM_ASM({ Module['localServerState']?.(!!$0); }, hosting);
}

/* Only an explicit refusal of the current attempt may interrupt a join.
 * The page can reply after the game has changed targets or left the menu. */
static atomic_int webJoinCheck;

EMSCRIPTEN_KEEPALIVE void cod2_web_join_refused(int request, int port)
{
    if (request > 0)
        atomic_compare_exchange_strong(&webJoinCheck, &request, port ? -2 : -1);
}

/* Com_Frame uses setjmp. The wasm linker cannot lower inline JavaScript
 * in that function, even when it arrives through link-time inlining. */
static __attribute__((noinline)) void Web_CheckJoin(const char *address, int sequence)
{
    MAIN_THREAD_EM_ASM({
        const relay = Module['gameTransport'];
        if (relay?.routeURL && !relay.suspended && !relay.hosting) {
            relay.checkJoin(UTF8ToString($0), reason =>
                Module._cod2_web_join_refused($1, reason === 'port' ? 1 : 0));
        }
    }, address, sequence);
}

const char *Web_JoinRefusal(void)
{
    extern const clientConnection_t *clc;
    static netadr_t target;
    static int sequence;
    if (!clc || clc->state != CA_CONNECTING || clc->serverAddress.type != NA_IP) {
        if (target.type == NA_IP) {
            target = (netadr_t){0};
            atomic_store(&webJoinCheck, 0);
        }
        return NULL;
    }
    const netadr_t *peer = &clc->serverAddress;
    if (target.type != NA_IP || peer->port != target.port ||
        memcmp(peer->ip, target.ip, sizeof(target.ip))) {
        target = *peer;
        sequence = sequence == INT_MAX ? 1 : sequence + 1;
        atomic_store(&webJoinCheck, sequence);
        Web_CheckJoin(NET_AdrToString(target), sequence);
    }
    int result = atomic_load(&webJoinCheck);
    if (result >= 0) return NULL;
    atomic_store(&webJoinCheck, 0);
    return result == -2 ? "This relay does not list that port. Check the server port."
                        : "This server is not on the list this relay can reach.";
}

/* A saturated renderer can queue seconds of identical menu backgrounds
 * before WebGL blocks the game thread. Poll the previous menu submission
 * without waiting. Com_EventLoop still runs on every callback, including
 * while Join Server is waiting for replies. */
static bool drewMenu;

int Host_MenuFrameReady(void)
{
    drewMenu = EM_ASM_INT({
        const gl = GLctx;
        if (!gl || !gl.cod2MenuFence) return 1;
        const fence = gl.cod2MenuFence;
        // Bound deferral even if a driver stops signalling its fences.
        if (performance.now() - gl.cod2MenuTime < 200 &&
            gl.clientWaitSync(fence, 0, 0) === gl.TIMEOUT_EXPIRED) return 0;
        gl.deleteSync(fence);
        gl.cod2MenuFence = null;
        return 1;
    });
    return drewMenu;
}

static void WebGameFrame(void)
{
    extern void Web_FitDisplay(void);
    Web_FitDisplay();
    if (atomic_load(&webDisplayRate) != appliedDisplayRate) Web_ApplyDisplayRate();
    drewMenu = false;
    trackGameFrame = false;
    Com_Frame();
    Web_KeepGoodbye();
    if (trackGameFrame) {
        const int seen = Web_LookAtGameFrames(1);
        const double now = emscripten_get_now();
        Web_HoldDone(&gameHold, seen / 16, now);
        if (Web_TrackGameFrame()) Web_HoldHanded(&gameHold, seen % 16, now);
    }
    if (drewMenu) {
        EM_ASM({
            const gl = GLctx;
            if (gl && gl.fenceSync && !gl.cod2MenuFence && !gl.isContextLost()) {
                gl.cod2MenuFence = gl.fenceSync(gl.SYNC_GPU_COMMANDS_COMPLETE, 0);
                gl.cod2MenuTime = performance.now();
                gl.flush();
            }
        });
    }
    webAnimationTime = -1.0;
    extern const clientConnection_t *clc;
    extern const dvar_t *com_sv_running;
    static int wasHosting;
    int hosting = com_sv_running && com_sv_running->current.enabled;
    if (hosting != wasHosting) {
        wasHosting = hosting;
        Web_LocalServerState(hosting);
    }
    extern LegacyHacks *legacyHacks;
    static int lastState = -1;
    static bool wasDownloading, wasReceiving, wasAwaitingKey;
    int state = clc ? (int)clc->state : CA_DISCONNECTED;
    int handled = Web_TakeHandledConnectionEvent();
    /* Both redirected and in-band downloads can start several frames after
     * CA_CONNECTED. Reveal the same screen UI_DrawConnectScreen just drew. */
    bool downloading = state == CA_CONNECTED && legacyHacks && legacyHacks->cl_downloadName[0];
    /* The UI counter also includes HTTP bytes. Only the connection's
     * own counter confirms a block arrived over the game connection. */
    bool receiving = downloading && clc->downloadCount > 0;
    /* A needcdkey reply changes the connection message without advancing
     * the state. Pass only the engine's status, never server-supplied text. */
    /* The page forgets a saved password that the server refused. Compare with the game's own
     * sentence, which is what the player reads. The server's text goes no further. */
    extern const char *Dvar_GetString(const char *name);
    extern const char *SEH_LocalizeTextMessage(const char *msg, const char *context, int flag);
    bool refusedPassword = false, needsPunkBuster = false;
    if (state == CA_DISCONNECTED && lastState >= CA_CONNECTING && lastState < CA_CONNECTED) {
        const char *refusal = SEH_LocalizeTextMessage("GAME_INVALIDPASSWORD", "error message", 1);
        const char *error = Dvar_GetString("com_errorMessage");
        refusedPassword = !strcmp(error, refusal ? refusal : "GAME_INVALIDPASSWORD");
        needsPunkBuster = !strcmp(error, PB_SERVER_REFUSES);
    }
    bool awaitingKey = state == CA_CONNECTING && !strcmp(clc->serverMessage, "EXE_AWAITINGCDKEYAUTH");
    if (lastState != state || handled || downloading != wasDownloading || receiving != wasReceiving ||
        awaitingKey != wasAwaitingKey) {
        lastState = state;
        /* Only a real active connection belongs in the launcher's recent list. */
        const char *peer = state == CA_ACTIVE && !hosting && clc->serverAddress.type == NA_IP
                         ? NET_AdrToString(clc->serverAddress) : NULL;
        /* Read the same server info as CG_ParseServerinfo, only after admission.
         * Info_ValueForKey keeps two results alive for this synchronous handoff. */
        const char *info = peer ? CL_GetConfigString(0) : NULL;
        const char *map = info ? Info_ValueForKey(info, "mapname") : NULL;
        const char *mode = info ? Info_ValueForKey(info, "g_gametype") : NULL;
        MAIN_THREAD_EM_ASM({
            Module['clientState']?.($0, $1 ? UTF8ToString($1) : null, !!$3, !!$4,
                                    $5 ? UTF8ToString($5) : null, $6 ? UTF8ToString($6) : null, !!$7, !!$8, !!$9);
            if ($2) Module['connectionEventComplete']?.();
        }, state, peer, handled, (int)downloading, (int)receiving, map, mode, (int)awaitingKey, (int)refusedPassword, (int)needsPunkBuster);
    }
    wasDownloading = downloading;
    wasReceiving = receiving;
    wasAwaitingKey = awaitingKey;
}

static bool WebSampleDisplayTime(double timestamp, void *unused)
{
    (void)unused;
    if (!atomic_load(&webFramesRunning)) return false;
    Web_SampleRefresh(&webRefresh, timestamp);
    webAnimationTime = timestamp;
    return true;
}

static void WebExtraFrame(void *unused)
{
    (void)unused;
    if (atomic_load(&webFramesRunning)) {
        double displayTime = webAnimationTime;
        webAnimationTime = -1.0;
        WebGameFrame();
        webAnimationTime = displayTime;
    }
#ifdef __EMSCRIPTEN_PTHREADS__
    atomic_store(&webExtraFramePending, 0);
#endif
    MAIN_THREAD_EM_ASM({ Module['backgroundFrameComplete']?.(); });
}

/* Called by the page clock. The engine and GL context belong to the same
 * thread that runs the normal animation frames. */
EMSCRIPTEN_KEEPALIVE void Sys_WebFrame(void)
{
    if (!atomic_load(&webFramesRunning))
        return;
#ifdef __EMSCRIPTEN_PTHREADS__
    if (webFrameQueue) {
        if (!atomic_exchange(&webExtraFramePending, 1) &&
            !emscripten_proxy_async(webFrameQueue, webFrameThread, WebExtraFrame, NULL)) {
            atomic_store(&webExtraFramePending, 0);
            EM_ASM({ Module['backgroundFrameComplete']?.(); });
        }
        return;
    }
#endif
    WebExtraFrame(NULL);
}

void Host_StartupError(const char *text)
{
    /* The page offers the CD key step for this one error. The engine passes on the
     * sentence, in the player's language, so the page can't know it by its name. */
    extern const char *SEH_LocalizeTextMessage(const char *msg, const char *context, int flag);
    const char *noKey = SEH_LocalizeTextMessage("EXE_ERR_INVALID_CD_KEY", "error message", 1);
    int needsKey = noKey && *noKey && strstr(text, noKey) != NULL;
    MAIN_THREAD_EM_ASM({ Module['startupError']?.(UTF8ToString($0), $1 === 1); }, text, needsKey);
}

/* What only the game knows about the server in this tab: whether it has a
 * rotation, and its players with their numbers. The status reply has no
 * numbers, and a name is no way to point at somebody. One line for each:
 * number, challenge, host, score, ping, name. The challenge is the connection's
 * own, so a number that somebody else took over can be told apart. */
static void Web_ReportServer(void)
{
    extern const char *Dvar_GetString(const char *dvarName);
    extern int G_GetClientScore(int clientNum);
    extern qboolean gameInitialized;
    extern const dvar_t *com_sv_running, *sv_maxclients;
    extern serverStatic_t svs;
    char list[64 * 96];
    int length = 0;
    if (!com_sv_running || !com_sv_running->current.enabled) return;
    for (int i = 0; i < sv_maxclients->current.integer && length < (int)sizeof(list) - 96; ++i) {
        const client_t *cl = &svs.clients[i];
        if (cl->state <= 1) continue;
        length += snprintf(list + length, 64, "%i %i %i %i %i ", i, cl->challenge,
                           cl->netchan.remoteAddress.type == NA_LOOPBACK,
                           gameInitialized ? G_GetClientScore(i) : 0, cl->ping);
        for (const char *c = cl->name; *c && c < cl->name + sizeof(cl->name); ++c)
            list[length++] = (unsigned char)*c < ' ' ? ' ' : *c;
        list[length++] = '\n';
    }
    const char *rotation = Dvar_GetString("sv_mapRotation");
    MAIN_THREAD_EM_ASM({ Module['serverReport']?.(!!$0, HEAPU8.slice($1, $1 + $2)); },
                       rotation && *rotation, list, length);
}

/* One console line from this page, for the server in this tab or to leave the
 * game. It waits for the next frame like a typed line, and needs no admin
 * password, which stays the host's own. An empty line only asks for the report. */
static void Web_Command(void *request)
{
    extern void Cbuf_AddText(const char *text);
    char *line = request;
    if (*line) {
        Cbuf_AddText(line);
        Cbuf_AddText("\n");
    }
    free(line);
    Web_ReportServer();
}

typedef struct {
    int number, challenge;
} WebKick;

/* Kick by number, and only the player the host saw there. A player who leaves
 * keeps the place as a zombie for a while, so it cannot change hands before
 * the line runs in the next frame. tempBanClient is the numbered form of the
 * game's own kick: a drop, and a short time in which the player stays out. */
static void Web_Kick(void *request)
{
    extern void Cbuf_AddText(const char *text);
    extern const dvar_t *com_sv_running, *sv_maxclients;
    extern serverStatic_t svs;
    WebKick kick = *(WebKick *)request;
    free(request);
    if (!com_sv_running || !com_sv_running->current.enabled ||
        kick.number < 0 || kick.number >= sv_maxclients->current.integer) return;
    const client_t *cl = &svs.clients[kick.number];
    if (cl->state <= 1 || cl->challenge != kick.challenge ||
        cl->netchan.remoteAddress.type == NA_LOOPBACK) return;
    char line[32];
    snprintf(line, sizeof(line), "tempBanClient %i\n", kick.number);
    Cbuf_AddText(line);
}

static void Web_OnGameThread(void (*work)(void *), void *request)
{
#ifdef __EMSCRIPTEN_PTHREADS__
    if (webFrameQueue) {
        if (!emscripten_proxy_async(webFrameQueue, webFrameThread, work, request)) free(request);
        return;
    }
#endif
    work(request);
}

EMSCRIPTEN_KEEPALIVE void cod2_web_kick(int number, int challenge)
{
    WebKick *kick = atomic_load(&webFramesRunning) ? malloc(sizeof(*kick)) : NULL;
    if (!kick) return;
    *kick = (WebKick){number, challenge};
    Web_OnGameThread(Web_Kick, kick);
}

EMSCRIPTEN_KEEPALIVE void cod2_web_command(const char *text)
{
    char *line = atomic_load(&webFramesRunning) ? strdup(text) : NULL;
    if (line) Web_OnGameThread(Web_Command, line);
}

static void Web_QuitAfterGraphicsLoss(void *unused)
{
    (void)unused;
    Com_Quit_f();
}

EMSCRIPTEN_KEEPALIVE void Sys_WebGraphicsLost(void)
{
    if (!atomic_exchange(&webFramesRunning, 0)) return;
    emscripten_cancel_main_loop();
    Host_StartupError("The browser lost the graphics context. Reload to restart the game.");
    /* Use the normal client, sound and server shutdown on the game thread.
     * Emscripten handles exit from a scheduled callback. */
    emscripten_async_call(Web_QuitAfterGraphicsLoss, NULL, 0);
}

void Host_RunMainLoop(void)
{
    /* Startup has queued the connection. Its request goes out from a frame. */
    Web_ApplyServerPassword(Dvar_SetStringByName);
    /* The threaded build transfers the canvas. Listen on the actual WebGL
     * surface and leave the separate GPU detection probe alone. */
    EM_ASM({
        GLctx?.canvas.addEventListener('webglcontextlost', () => {
            Module['_Sys_WebGraphicsLost']();
        }, {once: true});
    });
    if (emscripten_is_main_browser_thread()) {
        EM_ASM({ Module['enableBackgroundHost']?.(); });
    }
#ifdef __EMSCRIPTEN_PTHREADS__
    if (!emscripten_is_main_runtime_thread()) {
        webFrameThread = pthread_self();
        webFrameQueue = em_proxying_queue_create();
        if (!webFrameQueue)
            Sys_Error("Could not initialize the browser frame clock");
    }
#endif
    atomic_store(&webFramesRunning, 1);
    /* Emscripten's main loop runs its GL housekeeping but does not pass
     * the animation timestamp to WebGameFrame. Sample that same refresh first. */
    if (EM_ASM_INT({ return typeof requestAnimationFrame === 'function'; }))
        emscripten_request_animation_frame_loop(WebSampleDisplayTime, NULL);
    else
        webRefresh.interval = -1.0;
    emscripten_set_main_loop(WebGameFrame, 0, 1);
}

void Host_StopFrames(void)
{
    atomic_store(&webFramesRunning, 0);
}

void Host_Quit(int exitCode)
{
#ifdef __EMSCRIPTEN_PTHREADS__
    Web_CloseHost(NULL);
    Web_CloseRoute(NULL);
#endif
    emscripten_cancel_main_loop();
    /* SDL resizes the canvas when it destroys the window. Emscripten reads
     * GL_VIEWPORT on resize, which returns null for a lost context. Detach
     * it after the engine has finished using GL and before that resize. */
    EMSCRIPTEN_WEBGL_CONTEXT_HANDLE context = emscripten_webgl_get_current_context();
    if (context && emscripten_is_webgl_context_lost(context))
        emscripten_webgl_destroy_context(context);
    /* Remove SDL's page listeners while the worker they target is alive. */
    SDL_QuitSubSystem(SDL_INIT_VIDEO | SDL_INIT_EVENTS);
    if (!exitCode)
        MAIN_THREAD_EM_ASM({ Module['gameQuit'](); });
}
