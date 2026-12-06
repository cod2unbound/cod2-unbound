#if defined(COD2_X64)
#include "PC/qcommon/port_debug.h"
#endif
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "common_types.h"
#ifdef __EMSCRIPTEN__
#include "web/dvar_register.h"
#endif
#include "imports.h"
#include "cod2_feature_config.h"
#if COD2_CODX
#include "PC/qcommon/cod2x.h"
#endif
#include "PC/qcommon/crash_handler.h"
#if COD2_APPLE_SDK && defined(DEDICATED)
extern void MacServer_InstallSignals(void);
extern void MacServer_CheckQuit(void);
#endif
#if defined(__APPLE__) && defined(COD2_X64) && COD2_X64 && !defined(DEDICATED)
#if !defined(COD2_ENGINE_ONLY) || (defined(COD2_CODX) && COD2_CODX)
#include "platform/cod2x_native.h"
#endif
#include "platform/macos_system.h"
#include <strings.h>
#endif
/* The Windows CoD2x client has the same hooks, in src/win32/win_cod2x.c. */
#if COD2_WINDOWS_NATIVE && defined(COD2_X64) && COD2_X64 && \
    defined(COD2_CODX) && COD2_CODX && !defined(DEDICATED)
#define COD2_WIN_CODX_CLIENT 1
#include "platform/cod2x_native.h"
/* Its own header needs <windows.h>, which this file avoids. */
char *Win_Cod2xStartup(char *arguments);
#else
#define COD2_WIN_CODX_CLIENT 0
#endif
#ifdef __EMSCRIPTEN__
#    include <SDL2/SDL.h>
#    include <emscripten/emscripten.h>
#    include <emscripten/threading.h>
#    include <emscripten/html5.h>
#    include <stdatomic.h>
#    ifdef __EMSCRIPTEN_PTHREADS__
#        include <emscripten/proxying.h>
#    endif
#endif

extern struct WinVars_t g_wv;
#if defined(COD2_X64)
extern byte sys_packetReceived[MAX_MSGLEN];
#else
extern byte sys_packetReceived[16384];
#endif
static SysInfo sys_info;
static const dvar_t *sys_cpuGHz;
static const dvar_t *sys_sysMB;
static const dvar_t *sys_gpu;
static const dvar_t *sys_configSum;
static sysEvent_t eventQue[256];
static int eventHead;
static int eventTail;
static int sys_exitCode;

extern void Sys_InitMainThread(void);
extern language_t Win_InitLocalization(void);
extern void Dvar_Init(void);
extern double Sys_CpuGHz(void);
extern int Sys_SystemMemoryMB(void);
extern void Sys_DetectVideoCard(int maxLen, char *outDesc);
extern Bool Sys_SupportsSSE(void);
#ifndef __EMSCRIPTEN__
extern const dvar_t *Dvar_RegisterBool(const char *name, Bool value, int flags);
extern const dvar_t *Dvar_RegisterFloat(const char *name, float value, float min, float max, int flags);
extern const dvar_t *Dvar_RegisterInt(const char *name, int value, int min, int max, int flags);
extern const dvar_t *Dvar_RegisterString(const char *name, const char *value, int flags);
#endif
extern void Dvar_SetBool(const dvar_t *dvar, Bool value);
extern void Dvar_SetFloat(const dvar_t *dvar, float value);
extern void Dvar_SetInt(const dvar_t *dvar, int value);
extern void Dvar_SetString(const dvar_t *dvar, const char *value);
extern void Sys_CreateConsole(HINSTANCE hInstance);
extern void Sys_CreateSplashWindow(void);
extern void Sys_ShowSplashWindow(void);
extern void Sys_DestroySplashWindow(void);
extern void Sys_ShowConsole(int visLevel, qboolean quitOnClose);
extern void Sys_DestroyConsole(void);
extern void Sys_SetErrorText(const char *text);
extern int Sys_Milliseconds(void);
extern void Sys_InitStreamThread(void);
extern void Com_Init(char *commandLine);
extern void Com_Frame(void);
extern void Sys_StateHashFrame(void);
extern void Com_Printf(const char *fmt, ...);
extern void Com_Quit_f(void);
extern void Com_ShutdownEvents(void);
extern void Conbuf_AppendText(const char *msg);
extern char *Sys_ConsoleInput(void);
extern void IN_Init(void);
extern void IN_Shutdown(void);
extern void Key_Shutdown(void);
extern void Cmd_AddCommand(const char *name, void (*function)(void));
extern void Dvar_Shutdown(void);
extern void Cmd_Shutdown(void);
extern void Con_Shutdown(void);
extern void Win_ShutdownLocalization(void);
extern void RefreshQuitOnErrorCondition(void);
extern void CL_ShutdownHunkUsers(void);
extern void CL_ShutdownRef(void);
extern void NET_Restart(void);
extern void MSG_Init(msg_t *msg, byte *data, int length);
extern qboolean NET_GetPacket(netadr_t *adr, msg_t *msg);
extern void *Z_MallocInternal(int size);
extern void Z_FreeInternal(void *ptr);
#ifndef __EMSCRIPTEN__
extern int SDL_HasClipboardText(void);
extern char *SDL_GetClipboardText(void);
extern void SDL_free(void *ptr);
#endif
extern void I_strncpyz(char *dest, const char *src, int destsize);
extern void Cbuf_ExecuteText(int exec_when, const char *text);
extern void WinSleep(int msec);
extern MMRESULT timeBeginPeriod(int period);
extern MMRESULT timeEndPeriod(int period);
extern const char *Win_LocalizeRef(const char *ref);
extern int MessageBoxA(void *hWnd, const char *lpText, const char *lpCaption, unsigned int uType);
extern void MacPreferences_Synchronize(void);

static void Sys_In_Restart_f(void);
static void Sys_Net_Restart_f(void);
static Bool Sys_ShouldUpdateForInfoChange(void);

static void Sys_RegisterInfoDvars(void)
{
    sys_cpuGHz = Dvar_RegisterFloat("sys_cpuGHz", 0, -3.4028235e+38f, 3.4028235e+38f, 0x1011);
    sys_sysMB = Dvar_RegisterInt("sys_sysMB", 0, (int)0x80000000, 0x7fffffff, 0x1011);
    sys_gpu = Dvar_RegisterString("sys_gpu", "", 0x1011);
    sys_configSum = Dvar_RegisterInt("sys_configSum", 0, (int)0x80000000, 0x7fffffff, 0x1011);
}

void Sys_GetInfo(SysInfo *info)
{
    memcpy(info, &sys_info, sizeof(SysInfo));
}

void Sys_ArchiveInfo(int checksum)
{
    Sys_RegisterInfoDvars();

    Dvar_SetFloat(sys_cpuGHz, (float)sys_info.cpuGHz);
    Dvar_SetInt(sys_sysMB, sys_info.sysMB);
    Dvar_SetString(sys_gpu, sys_info.gpuDescription);
    Dvar_SetInt(sys_configSum, checksum);
}

void Sys_DirectXFatalError(void)
{

#if !COD2_APPLE_SDK || !defined(DEDICATED)
    {
        extern int g_gfxV60DllActive;
        extern void Com_Printf(const char *, ...);
        if (g_gfxV60DllActive) {
            static int n;
#if defined(COD2_X64)
            ++n;
            COD2_NATIVE_TRACE_ONLY(
            Com_Printf("[v60] Sys_DirectXFatalError #%d (wined3d device-loss; continuing)\n", n);
            )
#else
            Com_Printf("[v60] Sys_DirectXFatalError #%d (wined3d device-loss; continuing)\n", ++n);
#endif
            if (n < 1000)
                return;
        }
    }
#endif
    const char *title = Win_LocalizeRef("WIN_DIRECTX_INIT_TITLE");
    const char *body = Win_LocalizeRef("WIN_DIRECTX_INIT_BODY");
    MessageBoxA(0, body, title, 0x10);
    exit(-1);
}

void Sys_OutOfMemErrorInternal(const char *filename, int line)
{
    Com_Printf("Out of memory: filename '%s', line %d\n", filename, line);
    const char *title = Win_LocalizeRef("WIN_OUT_OF_MEM_TITLE");
    const char *body = Win_LocalizeRef("WIN_OUT_OF_MEM_BODY");
    MessageBoxA(0, body, title, 0x10);
    exit(-1);
}

void Sys_StartProcess(const char *exeName, qboolean doexit)
{
#if defined(__APPLE__) && defined(COD2_X64)
    extern int MacLaunch_Application(const char *bundleName);
    extern void game_dprintf(const char *format, ...);
    const char *application;
    if (strstr(exeName, "cod2sp"))
        application = "Call of Duty 2.app";
    else if (strstr(exeName, "cod2mp"))
        application = "Call of Duty 2 Multiplayer.app";
    else {
        game_dprintf("Trying to start unknown process: %s", exeName);
        return;
    }
    if (MacLaunch_Application(application) && doexit)
        Cbuf_ExecuteText(2, "quit\n");
#else
    Com_Printf("Sys_StartProcess: not supported on Linux (%s)\n", exeName);
#endif
}

void Sys_Error(const char *error, ...)
{
    char text[4096];
    va_list argptr;
#if defined(COD2_X64) && COD2_X64 && defined(COD2_CODX) && COD2_CODX
    /* A fatal error is reported once (CoD2x linux/error.cpp): to CoD2x when
       CoD2x-layer code raised it, else to the report receiver. During Com_Error the
       site is Com_Error's caller. */
    extern qboolean com_errorEntered;
    extern const void *com_errorCaller;
    extern void Cod2x_ReportFatal(const char *message, const void *site);
    static int reported;
    const void *site = com_errorEntered && com_errorCaller ? com_errorCaller : __builtin_return_address(0);
#endif

#if defined(COD2_X64)
    extern qboolean com_errorEntered;
    com_errorEntered = 1;
#endif
    va_start(argptr, error);
    vsnprintf(text, sizeof(text), error, argptr);
    va_end(argptr);
    sys_exitCode = 1;
#ifdef __EMSCRIPTEN__
    MAIN_THREAD_EM_ASM({ Module['startupError']?.(UTF8ToString($0)); }, text);
#endif
#if defined(COD2_X64) && COD2_X64 && defined(COD2_CODX) && COD2_CODX
    if (!reported) {
        reported = 1;
        Cod2x_ReportFatal(text, site);
    }
#endif

#if defined(__APPLE__) && defined(COD2_X64) && COD2_X64 && !defined(DEDICATED) && (!defined(COD2_ENGINE_ONLY) || (defined(COD2_CODX) && COD2_CODX))
    Cod2xNative_Shutdown();
#endif
#if COD2_WIN_CODX_CLIENT
    Cod2xNative_Shutdown();
#endif
    Sys_DestroySplashWindow();
    timeEndPeriod(1);
#if !COD2_APPLE_SDK || !defined(DEDICATED)
    IN_Shutdown();
#endif
#if !COD2_APPLE_SDK || !defined(DEDICATED)
    CL_ShutdownHunkUsers();
    CL_ShutdownRef();
#endif

    Conbuf_AppendText(text);
    Conbuf_AppendText("\n");
    Sys_SetErrorText(text);
    Sys_ShowConsole(1, 1);
#if defined(__APPLE__) && defined(COD2_X64) && !defined(DEDICATED)
    /* Windows Sys_Error displays the actual engine error before exiting. The
     * terminal-only native system console cannot provide that explanation. */
    const char *title = Win_LocalizeRef("WIN_ERROR");
    MessageBoxA(NULL, text, !strcmp(title, "WIN_ERROR") ? "Error" : title, 0x10);
#endif

    for (;;) {
        Com_Quit_f();
    }
}

void Sys_NormalExit(void)
{
#if defined(__APPLE__) && defined(COD2_X64) && !defined(DEDICATED)
    MacSystem_EndSession();
#endif
}

void Sys_Print(const char *msg)
{
    Conbuf_AppendText(msg);
}

#if !defined(__APPLE__) || !defined(COD2_X64) || defined(DEDICATED)
char *Sys_GetClipboardData(void)
{
#if defined(COD2_X64) || defined(__EMSCRIPTEN__)
    /* Every caller releases this result through Z_FreeInternal. */
    char *text = (char *)Z_MallocInternal(1);
    if (text)
        text[0] = '\0';
    return text;
#else
    return (char *)"";
#endif
}
#endif

static void Sys_QueEventInternal(int time, sysEventType_t type, int value, int value2, int ptrLength, void *ptr)
{
    sysEvent_t *ev;
    int idx;

    idx = eventHead & 0xFF;
    ev = &eventQue[idx];

    if (eventHead - eventTail > 255) {
        Com_Printf("Sys_QueEvent: overflow\n");
        if (ev->evPtr) {
            Z_FreeInternal(ev->evPtr);
        }
        eventTail++;
    }

    eventHead++;

    if (time == 0) {
        time = Sys_Milliseconds();
    }

    ev->evTime = time;
    ev->evType = type;
    ev->evValue = value;
    ev->evValue2 = value2;
    ev->evPtrLength = ptrLength;
    ev->evPtr = ptr;
}

void Sys_QueEvent(int time, sysEventType_t type, int value, int value2, int ptrLength, void *ptr)
{
    Sys_QueEventInternal(time, type, value, value2, ptrLength, ptr);
}

static void Sys_In_Restart_f(void)
{
#if !COD2_APPLE_SDK || !defined(DEDICATED)
    IN_Shutdown();
#endif
#if !COD2_APPLE_SDK || !defined(DEDICATED)
    IN_Init();
#endif
}

static void Sys_Net_Restart_f(void)
{
    NET_Restart();
}

void Sys_Init(void)
{
    timeBeginPeriod(1);

#if !COD2_APPLE_SDK || !defined(DEDICATED)
    Cmd_AddCommand("in_restart", Sys_In_Restart_f);
#endif
    Cmd_AddCommand("net_restart", Sys_Net_Restart_f);

#if COD2_APPLE_SDK
    Com_Printf("CPU maximum frequency is %.2lf GHz\n", sys_info.cpuGHz);
    Com_Printf("System memory is %i MB\n", sys_info.sysMB);
#else
    Com_Printf("Measured CPU speed is %.2lf GHz\n", sys_info.cpuGHz);
    Com_Printf("System memory is %i MB (capped at 1 GB)\n", sys_info.sysMB);
#endif
    Com_Printf("Video card is \"%s\"\n", sys_info.gpuDescription);
    Com_Printf("Streaming SIMD Extensions (SSE) %ssupported\n", sys_info.SSE ? "" : "not ");
    Com_Printf("\n");
#if !COD2_APPLE_SDK || !defined(DEDICATED)
    IN_Init();
#endif
}

void Sys_LoadingKeepAlive(void)
{

#if defined(__APPLE__) && defined(COD2_X64) && COD2_X64 && !defined(DEDICATED) && (!defined(COD2_ENGINE_ONLY) || (defined(COD2_CODX) && COD2_CODX))
    Cod2xNative_Heartbeat();
#endif
#if COD2_WIN_CODX_CLIENT
    Cod2xNative_Heartbeat();
#endif
    UpdateSystemActivity(0);
}

static HINSTANCE g_hInstance;

#ifdef __EMSCRIPTEN__
#include "web/frame_clock.h"

void Web_PlayerKeyMenu(int open)
{
    MAIN_THREAD_EM_ASM({ Module['playerKeyMenu'](!!$0); }, open);
}

static atomic_int webFramesRunning;
static double webAnimationTime = -1.0;

static atomic_int webPageHidden;
static int webTimerInterval = -1;
static WebRefreshClock webRefresh;


EMSCRIPTEN_KEEPALIVE void Sys_WebSetPageHidden(int hidden)
{
    atomic_store(&webPageHidden, hidden);
}

double Sys_WebFrameTime(int frameCap)
{
    extern const dvar_t *r_swapInterval;
    int interval = -1;
    /* Keep capped frames on the display clock when it can meet the requested
     * rate. Timers introduce visible jitter at e.g. 30 FPS on a 60 Hz screen. */
    int exceedsRefresh = Web_ExceedsRefresh(&webRefresh, frameCap);
    if (exceedsRefresh && r_swapInterval && !r_swapInterval->current.enabled &&
        !atomic_load(&webPageHidden)) {
        interval = frameCap > 0 ? 1000 / frameCap : 1;
        if (interval < 1) interval = 1;
    }
    if (interval != webTimerInterval) {
        int result = interval < 0 ? emscripten_set_main_loop_timing(EM_TIMING_RAF, 1)
                                  : emscripten_set_main_loop_timing(EM_TIMING_SETTIMEOUT, interval);
        if (!result) webTimerInterval = interval;
    }
    /* A timer-driven frame can fall between display refreshes. */
    return webTimerInterval < 0 && webAnimationTime >= 0.0 ? webAnimationTime : EM_ASM_DOUBLE({
        return performance.now();
    });
}

#ifdef __EMSCRIPTEN_PTHREADS__
static em_proxying_queue *webFrameQueue;
static pthread_t webFrameThread;
static atomic_int webExtraFramePending;
#endif

static void WebGameFrame(void)
{
    Com_Frame();
    webAnimationTime = -1.0;
    extern const clientConnection_t *clc;
    extern const dvar_t *com_sv_running;
    static int wasHosting;
    int hosting = com_sv_running && com_sv_running->current.enabled;
    if (hosting != wasHosting) {
        wasHosting = hosting;
        MAIN_THREAD_EM_ASM({ Module['localServerState']?.(!!$0); }, hosting);
    }
    static int lastState = -1;
    int state = clc ? (int)clc->state : CA_DISCONNECTED;
    if (lastState != state) {
        lastState = state;
        MAIN_THREAD_EM_ASM({ Module['clientState']?.($0); }, state);
    }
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

#endif

static void cr_atexit_diag(void)
{
    extern void Com_Printf(const char *, ...);
#if defined(COD2_X64)
    COD2_NATIVE_TRACE_ONLY(
#endif
    Com_Printf("[ATEXIT] process exiting via CRT exit()/return\n");
#if defined(COD2_X64)
    )
#endif
}

#if !COD2_APPLE_SDK && !defined(__EMSCRIPTEN__)
/* A CRT secure-function failure (e.g. a buffer size wrong on x64) invokes the invalid-parameter
   handler, which by default __fastfails -- terminating abruptly with no SEH report. Trap it so it
   logs and CONTINUES (returns an error to the caller) instead of killing the process. */
#if defined(__MINGW32__) && defined(COD2_X64)
#include <stdlib.h>
static void __cdecl cr_inv_param(const wchar_t *e, const wchar_t *f, const wchar_t *fl, unsigned int line, uintptr_t r)
#else
typedef void(__cdecl *cr_invh_t)(const void *, const void *, const void *, unsigned int, void *);
extern cr_invh_t __cdecl _set_invalid_parameter_handler(cr_invh_t);
static void __cdecl cr_inv_param(const void *e, const void *f, const void *fl, unsigned int line, void *r)
#endif
{
    /* Safety net: a CRT secure-function invalid parameter would otherwise __fastfail (abrupt exit,
       no SEH report). Swallow it and continue so the caller just gets an error return. */
    extern void Com_Printf(const char *, ...);
    (void)e; (void)f; (void)fl; (void)r; (void)line;
    static int n;
    if (n++ < 3)
        Com_Printf("[INVPARAM] CRT invalid-parameter trapped -- continuing\n");
}

#if defined(COD2_X64) && defined(_DEBUG)
/* CRT debug-heap corruption diagnostic (x64): records each non-CRT allocation's
   request#/size + up to 4 exe-range return addresses in a ring, and on the first
   heap-check corruption report dumps the ring + the report to cod2_heapdiag.txt.
   Match the corrupted block (#N in the report) to its allocator stack, symbolize
   via the .map (secoff = rip_rel - 0x1000; imagebase 0x140000000). Enabled only in
   the x64 debug build; gated behind env COD2_NATIVE_TRACE so normal runs are unaffected. */
#include <crtdbg.h>
extern unsigned short __stdcall RtlCaptureStackBackTrace(unsigned long, unsigned long, void **, unsigned long *);
#define HD_RING 16384
static struct hd_ent { long req; unsigned sz; void *fr[4]; } g_hdRing[HD_RING];
static volatile long g_hdPos;
static uintptr_t g_hdBase, g_hdLimit;
static FILE *g_hdFile;
static volatile long g_hdDumped;
static _CRT_ALLOC_HOOK g_hdPrevAlloc;

static int __cdecl hd_alloc_hook(int t, void *p, size_t sz, int bu, long req,
                                 const unsigned char *fn, int ln)
{
    if (t == _HOOK_ALLOC && bu != _CRT_BLOCK) {
        long idx = g_hdPos++;
        struct hd_ent *e = &g_hdRing[idx & (HD_RING - 1)];
        void *fr[16];
        unsigned short n = RtlCaptureStackBackTrace(2, 16, fr, 0);
        int k = 0;
        e->req = req; e->sz = (unsigned)sz;
        for (unsigned short j = 0; j < n && k < 4; j++) {
            uintptr_t a = (uintptr_t)fr[j];
            if (a >= g_hdBase && a < g_hdLimit) e->fr[k++] = fr[j];
        }
        while (k < 4) e->fr[k++] = 0;
    }
    return g_hdPrevAlloc ? g_hdPrevAlloc(t, p, sz, bu, req, fn, ln) : 1;
}

static int __cdecl hd_report_hook(int type, char *msg, int *ret)
{
    if (g_hdFile && msg &&
        (strstr(msg, "DAMAGE") || strstr(msg, "corrupt") || strstr(msg, "CORRUPT"))) {
        fprintf(g_hdFile, "%s", msg);
        if (_InterlockedCompareExchange(&g_hdDumped, 1, 0) == 0) {
            long pos = g_hdPos;
            long start = pos > HD_RING ? pos - HD_RING : 0;
            fprintf(g_hdFile, "\n==== ALLOC RING (base=%016llx) req start=%ld end=%ld ====\n",
                    (unsigned long long)g_hdBase, start, pos);
            for (long i = start; i < pos; i++) {
                struct hd_ent *e = &g_hdRing[i & (HD_RING - 1)];
                fprintf(g_hdFile, "req=%ld sz=%u fr= %llx %llx %llx %llx\n", e->req, e->sz,
                        (unsigned long long)(uintptr_t)e->fr[0], (unsigned long long)(uintptr_t)e->fr[1],
                        (unsigned long long)(uintptr_t)e->fr[2], (unsigned long long)(uintptr_t)e->fr[3]);
            }
            fprintf(g_hdFile, "==== END RING ====\n");
        }
        fflush(g_hdFile);
    }
    if (ret) *ret = 0; /* don't abort/break -- continue */
    return 1;           /* handled */
}

static void cr_heapdiag_init(void)
{
    /* declare with the real prototype so the 8-byte HMODULE isn't truncated */
    extern void *__stdcall GetModuleHandleA(const char *);
    if (!COD2_NATIVE_TRACE_ENABLED()) return;
    g_hdBase = (uintptr_t)GetModuleHandleA(NULL);
    g_hdLimit = g_hdBase + 0x800000; /* ~8MB exe span */
    g_hdFile = fopen("cod2_heapdiag.txt", "w");
    if (g_hdFile) setvbuf(g_hdFile, NULL, _IONBF, 0);
    _CrtSetReportMode(_CRT_ERROR, _CRTDBG_MODE_FILE | _CRTDBG_MODE_DEBUG);
    _CrtSetReportMode(_CRT_ASSERT, _CRTDBG_MODE_FILE | _CRTDBG_MODE_DEBUG);
    _CrtSetReportHook(hd_report_hook);
    g_hdPrevAlloc = _CrtSetAllocHook(hd_alloc_hook);
    _CrtSetDbgFlag(_CrtSetDbgFlag(_CRTDBG_REPORT_FLAG) | _CRTDBG_ALLOC_MEM_DF | _CRTDBG_CHECK_EVERY_128_DF);
}
#endif

#endif

#if defined(_WIN32) && defined(__GNUC__) && defined(COD2_X64)
__attribute__((stdcall))
#endif
int WinMain(HINSTANCE hInstance, HINSTANCE hPrevInstance, LPSTR lpCmdLine, int nCmdShow)
{
#if defined(COD2_X64)
    COD2_InitNativeTracing();
#endif
    char cwd[256];

#ifdef _WIN32

    setvbuf(stdout, NULL, _IONBF, 0);
    setvbuf(stderr, NULL, _IONBF, 0);
#endif

#ifndef __EMSCRIPTEN__

#if defined(__APPLE__) && defined(COD2_X64) && COD2_X64 && !defined(DEDICATED)
#if defined(COD2_CODX) && COD2_CODX
    Sys_InstallCrashHandler("opencod2 CoD2x native", COD2X_RELEASE " compatibility",
                            COD2_VERSION_DATE, "native launch (command line omitted)");
#else
    Sys_InstallCrashHandler("CoD2 MP " COD2_VERSION_SHORT, COD2_VERSION_SHORT,
                            COD2_VERSION_DATE, "native launch (command line omitted)");
#endif
#if defined(COD2_CODX) && COD2_CODX
    Cod2xNativeURL_Install();
    if (lpCmdLine && !strncasecmp(lpCmdLine, "cod2x://", 8)) {
        if (!Cod2xNativeURL_Queue(lpCmdLine))
            fprintf(stderr, "CoD2 Unbound: rejected launch link; only connect and password are accepted.\n");
        lpCmdLine = "";
    }
#endif
#else
    Sys_InstallCrashHandler("CoD2 MP " COD2_VERSION_SHORT, COD2_VERSION_SHORT,
                            COD2_VERSION_DATE, lpCmdLine);
#if COD2_WIN_CODX_CLIENT
    /* CoD2x's checks of the game folder, its registry values and cod2x:// links. */
    lpCmdLine = Win_Cod2xStartup(lpCmdLine);
#endif
#endif
#endif
    { extern int atexit(void (*)(void)); atexit(cr_atexit_diag); }
#if !COD2_APPLE_SDK && !defined(__EMSCRIPTEN__)
    _set_invalid_parameter_handler(cr_inv_param);
#endif
#if defined(COD2_X64) && defined(_DEBUG) && !COD2_APPLE_SDK && !defined(__EMSCRIPTEN__)
    cr_heapdiag_init();
#endif

    Sys_InitMainThread();
#if COD2_APPLE_SDK && defined(DEDICATED)
    MacServer_InstallSignals();
#endif
    Win_InitLocalization();
    Dvar_Init();
#if defined(__APPLE__) && defined(COD2_X64) && COD2_X64 && !defined(DEDICATED)
#if !defined(COD2_ENGINE_ONLY) || (defined(COD2_CODX) && COD2_CODX)
    Cod2xNativeURL_SetupPaths();
#endif
#if !COD2_CODX
    // Upstream CoD2x deliberately disables the improper-quit recovery prompt.
    int previousExit = MacSystem_BeginSession();
    if (previousExit == -2) return 0; /* The previous process is still alive. */
    if (previousExit < 0) Sys_Error("Could not create the game session marker");
    if (previousExit) {
        const char *title = Win_LocalizeRef("WIN_IMPROPER_QUIT_TITLE");
        const char *body = Win_LocalizeRef("WIN_IMPROPER_QUIT_BODY");
        if (!strcmp(title, "WIN_IMPROPER_QUIT_TITLE")) title = "Run In Safe Mode?";
        if (!strcmp(body, "WIN_IMPROPER_QUIT_BODY"))
            body = "It appears that Call of Duty(R) 2 did not quit properly the last time it ran.\nDo you want to run the game in safe mode?\n\nThis is recommended for most people.\nIt will change your system settings but not your controls.";
        int answer = MessageBoxA(NULL, body, title, 0x33);
        if (answer == 2) return 0; /* Preserve the abnormal-exit marker. */
        if (answer == 6) { extern void Com_SetSafeMode(void); Com_SetSafeMode(); }
    }
    if (!MacSystem_MarkSession()) Sys_Error("Could not write the game session marker");
#endif
#endif

    {
#if COD2_APPLE_SDK
        extern const dvar_t *sv_disableClientConsole;
        if (!sv_disableClientConsole)
            sv_disableClientConsole = Dvar_RegisterBool("sv_disableClientConsole", 0, 0x1008);
#else
        extern int sv_disableClientConsole;
        if (!sv_disableClientConsole)
            sv_disableClientConsole = (int)Dvar_RegisterBool("sv_disableClientConsole", 0, 0x1008);
#endif
    }

    sys_info.cpuGHz = Sys_CpuGHz();
    sys_info.sysMB = Sys_SystemMemoryMB();
    Sys_DetectVideoCard(0x200, sys_info.gpuDescription);
    sys_info.SSE = Sys_SupportsSSE();

    {
        const dvar_t *sys_SSE = Dvar_RegisterBool("sys_SSE", 0, 0);
        Dvar_SetBool(sys_SSE, sys_info.SSE);
    }

    g_hInstance = hInstance;
    Sys_CreateConsole(hInstance);
#ifndef DEDICATED
    Sys_CreateSplashWindow();
#if defined(COD2_X64) && defined(__APPLE__)
    /* Com_Init shows it once the existing parser has applied fs_basepath. */
#else
    Sys_ShowSplashWindow();
#endif
#endif
    Sys_Milliseconds();
    Sys_InitStreamThread();

#ifdef DEDICATED

    {
        static char ded_cmdline[2048];
#if COD2_APPLE_SDK
        snprintf(ded_cmdline, sizeof(ded_cmdline), "+set dedicated 1 %s",
#else
        snprintf(ded_cmdline, sizeof(ded_cmdline), "+set dedicated 2 %s",
#endif
                 lpCmdLine ? lpCmdLine : "");
        Com_Init(ded_cmdline);
    }
#else
    Com_Init(lpCmdLine);
#endif

#if defined(__APPLE__) && defined(COD2_X64) && COD2_X64 && !defined(DEDICATED) && (!defined(COD2_ENGINE_ONLY) || (defined(COD2_CODX) && COD2_CODX))
    Cod2xNative_Init();
#endif
#if COD2_WIN_CODX_CLIENT
    Cod2xNative_Init();
#endif

    getcwd(cwd, sizeof(cwd));
    Com_Printf("Working directory: %s\n", cwd);

#ifdef __EMSCRIPTEN__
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
    return 0;
#else

    for (;;) {
#if COD2_APPLE_SDK && defined(DEDICATED)
        MacServer_CheckQuit();
#endif
#if defined(__APPLE__) && defined(COD2_X64) && COD2_X64 && !defined(DEDICATED)
#if !defined(COD2_ENGINE_ONLY) || (defined(COD2_CODX) && COD2_CODX)
        Cod2xNative_Frame();
#endif
        { extern void MacInput_WaitIfMinimized(void); MacInput_WaitIfMinimized(); }
#endif
#if COD2_WIN_CODX_CLIENT
        Cod2xNative_Frame();
#endif
        Com_Frame();
#if (defined(__APPLE__) || COD2_WINDOWS_NATIVE) && defined(COD2_X64) && COD2_X64 && \
    defined(COD2_CODX) && COD2_CODX && !defined(DEDICATED)
        Cod2xNative_FrameDone();
#endif
        Sys_StateHashFrame();
    }

    return 0;
#endif
}

void Sys_Quit(void)
{
    int i;
    sysEvent_t *ev;
#ifdef __EMSCRIPTEN__
    atomic_store(&webFramesRunning, 0);
#endif
#if defined(__APPLE__) && defined(COD2_X64) && !defined(DEDICATED)
    if (!sys_exitCode) Sys_NormalExit();
#endif

#if defined(__APPLE__) && defined(COD2_X64) && COD2_X64 && !defined(DEDICATED) && (!defined(COD2_ENGINE_ONLY) || (defined(COD2_CODX) && COD2_CODX))
    Cod2xNative_Shutdown();
#endif
#if COD2_WIN_CODX_CLIENT
    Cod2xNative_Shutdown();
#endif
    timeEndPeriod(1);
#if !COD2_APPLE_SDK || !defined(DEDICATED)
    IN_Shutdown();
#endif
#if !COD2_APPLE_SDK || !defined(DEDICATED)
    Key_Shutdown();
#endif
    Sys_DestroyConsole();
    Win_ShutdownLocalization();
    RefreshQuitOnErrorCondition();
    Dvar_Shutdown();
    Cmd_Shutdown();
#if !COD2_APPLE_SDK || !defined(DEDICATED)
    Con_Shutdown();
#endif
    Com_ShutdownEvents();

    while (eventHead > eventTail) {
        int idx = eventTail & 0xFF;
        eventTail++;
        ev = &eventQue[idx];
        if (ev->evPtr) {
            Z_FreeInternal(ev->evPtr);
        }
    }

    MacPreferences_Synchronize();
#ifdef __EMSCRIPTEN__
    emscripten_cancel_main_loop();
    /* Remove SDL's page listeners while the worker they target is alive. */
    SDL_QuitSubSystem(SDL_INIT_VIDEO | SDL_INIT_EVENTS);
    if (!sys_exitCode)
        MAIN_THREAD_EM_ASM({ Module['gameQuit'](); });
#endif
    exit(sys_exitCode);
}

sysEvent_t Sys_GetEvent(void)
{
    sysEvent_t ev;
    char *s;
    int len;
    msg_t netmsg;
    netadr_t adr;

#if !defined(COD2_X64)
#if !COD2_APPLE_SDK || !defined(DEDICATED)
    extern void IN_Frame(void);
    IN_Frame();
#endif
#endif

    if (eventTail < eventHead) {
        int idx = eventTail & 0xFF;
        eventTail++;
        return eventQue[idx];
    }

#if defined(COD2_X64)
#if !COD2_APPLE_SDK || !defined(DEDICATED)
    extern void IN_Frame(void);
    IN_Frame();
#endif
#endif
    s = Sys_ConsoleInput();
    if (s) {
        len = strlen(s);
        char *b = (char *)Z_MallocInternal(len + 1);
        I_strncpyz(b, s, len + 1);
        Sys_QueEventInternal(0, (sysEventType_t)4, 0, 0, len + 1, b);
    }

#if defined(COD2_X64)
    MSG_Init(&netmsg, sys_packetReceived, MAX_MSGLEN);
#else
    MSG_Init(&netmsg, sys_packetReceived, 0x4000);
#endif
#if COD2_APPLE_SDK
    memset(&adr, 0, sizeof(adr));
#endif
    if (NET_GetPacket(&adr, &netmsg)) {
#if COD2_APPLE_SDK || defined(__EMSCRIPTEN__)
        len = netmsg.cursize - netmsg.readcount + (int)sizeof(netadr_t);
        byte *buf = (byte *)Z_MallocInternal(len);
        memcpy(buf, &adr, sizeof(netadr_t));
        memcpy(buf + sizeof(netadr_t), netmsg.data + netmsg.readcount, netmsg.cursize - netmsg.readcount);
#else
        len = netmsg.cursize - netmsg.readcount + 12;
        byte *buf = (byte *)Z_MallocInternal(len);
        memcpy(buf, &adr, 12);
        memcpy(buf + 12, netmsg.data + netmsg.readcount, netmsg.cursize - netmsg.readcount);
#endif
        Sys_QueEventInternal(0, (sysEventType_t)5, 0, 0, len, buf);
    }

    if (eventTail < eventHead) {
        int idx = eventTail & 0xFF;
        eventTail++;
        return eventQue[idx];
    }

    memset(&ev, 0, sizeof(ev));
    ev.evTime = Sys_Milliseconds();
    return ev;
}

static Bool Sys_ShouldUpdateForInfoChange(void)
{
    Sys_RegisterInfoDvars();
    Sys_ArchiveInfo(0);

    const char *title = Win_LocalizeRef("WIN_COMPUTER_CHANGE_TITLE");
    const char *body = Win_LocalizeRef("WIN_COMPUTER_CHANGE_BODY");
    return MessageBoxA(0, body, title, 0x44) == 6;
}

Bool Sys_HasConfigureChecksumChanged(int checksum)
{
    Bool result;

    Sys_RegisterInfoDvars();

    if (sys_configSum->current.integer != 0 && sys_configSum->current.integer != checksum) {
        const char *title = Win_LocalizeRef("WIN_CONFIGURE_UPDATED_TITLE");
        const char *body = Win_LocalizeRef("WIN_CONFIGURE_UPDATED_BODY");
        result = (MessageBoxA(0, body, title, 0x44) == 6);
    } else {
        result = 0;
    }

    if (sys_configSum->current.integer == 0 || sys_configSum->current.integer != checksum) {
        Dvar_SetInt(sys_configSum, checksum);
    }

    return result;
}

Bool Sys_HasInfoChanged(void)
{
    double cpuCurrent;
    int sysMBCurrent;

    Sys_RegisterInfoDvars();

    cpuCurrent = (double)sys_cpuGHz->current.value;

#if defined(COD2_X64) && (defined(__APPLE__) || defined(__linux__) || COD2_WINDOWS_NATIVE)
    if (cpuCurrent > sys_info.cpuGHz * (double)1.1f || cpuCurrent < sys_info.cpuGHz * (double)0.9f) {
#else
    if (cpuCurrent > sys_info.cpuGHz * 1.1 || cpuCurrent < sys_info.cpuGHz * 0.9) {
#endif
        return Sys_ShouldUpdateForInfoChange();
    }

    sysMBCurrent = sys_sysMB->current.integer;
    if (sysMBCurrent > sys_info.sysMB + 32 || sysMBCurrent < sys_info.sysMB - 32) {
        return Sys_ShouldUpdateForInfoChange();
    }

    if (strcmp((const char *)sys_gpu->current.string, sys_info.gpuDescription) != 0) {
        return Sys_ShouldUpdateForInfoChange();
    }

    return 0;
}
