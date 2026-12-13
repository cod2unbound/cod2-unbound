#include "common_types.h"
#if (COD2_X64 || COD2_FEATURE_SCRIPT_HTTP) && defined(COD2_CODX) && COD2_CODX
#include "imports.h"
#include "g_cod2x_script.h"
#include "../qcommon/cod2x_http.h"
#include "../qcommon/cod2x_websocket.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Script functions CoD2x 1.4.6.8 gives mods for talking to web services:
   http_fetch and the websocket calls here, the match calls in cod2x_match.c. Answers arrive
   on later frames and run the script's callbacks. */

extern void Com_Printf(const char *fmt, ...);
extern void Com_DPrintf(const char *fmt, ...);
extern const char *va(const char *fmt, ...);
extern const char *Dvar_GetString(const char *dvarName);
extern int I_stricmp(const char *s1, const char *s2);
extern unsigned int Scr_GetNumParam(void);
extern const char *Scr_GetString(unsigned int index);
extern int Scr_GetInt(unsigned int index);
extern int Scr_GetFunc(unsigned int index);
extern void Scr_Error(const char *error);
extern void Scr_AddUndefined(void);
extern void Scr_AddString(const char *value);
extern void Scr_AddInt(int value);
extern void Scr_AddBool(int value);
extern void Scr_MakeArray(void);
extern void Scr_AddArray(void);
extern scr_thread_t Scr_ExecThread(scr_func_t handle, unsigned int paramcount);
extern void Scr_FreeThread(int handle);
extern int Scr_IsSystemActive(int inst);
extern level_locals_t level;

/* CoD2x's HTTP client keeps at most this much of an answer. */
#define FETCH_MAX_RECEIVE (3u * 1024u * 1024u)
/* and reads this many header lines of it. */
#define FETCH_MAX_HEADERS 30

/* ---- which scripts a callback belongs to ---------------------------------- */

/* A callback is a place in the compiled scripts, and every map load and
   restart compiles them again. The same map, gametype and program size give
   the same places, so a request made before a map_restart can still answer;
   after any other change its callbacks are not run. A shutdown drops what is
   still on its way, as CoD2x's client is deleted then. */
static unsigned int scriptGeneration;

void GScr_Cod2xScopeNow(Cod2xScriptScope *scope)
{
    snprintf(scope->map, sizeof(scope->map), "%s", Dvar_GetString("mapname"));
    snprintf(scope->gametype, sizeof(scope->gametype), "%s", Dvar_GetString("g_gametype"));
    scope->programLength = (unsigned int)((struct scrCompilePub_t *)imp_scrCompilePub)->programLen;
    scope->generation = scriptGeneration;
}

static int Script_ScopeDropped(const Cod2xScriptScope *scope)
{
    return scope->generation != scriptGeneration;
}

int GScr_Cod2xScopeCallable(const Cod2xScriptScope *scope)
{
    Cod2xScriptScope now;
    if (Script_ScopeDropped(scope) || !Scr_IsSystemActive(1))
        return 0;
    GScr_Cod2xScopeNow(&now);
    return !strcmp(now.map, scope->map) && !strcmp(now.gametype, scope->gametype) &&
           now.programLength == scope->programLength;
}

void GScr_Cod2xRunCallback(int handle, unsigned int paramcount)
{
    Scr_FreeThread(Scr_ExecThread(handle, paramcount));
}

/* ---- http_fetch ------------------------------------------------------------- */

typedef struct {
    int onDone, onError;
    char *url;
    Cod2xScriptScope scope;
} ScriptFetch;

static int fetchPending;

typedef struct {
    const char *name, *value;
    size_t nameLength, valueLength;
} FetchHeader;

static int Fetch_CompareHeaders(const void *a, const void *b)
{
    const FetchHeader *x = a, *y = b;
    size_t length = x->nameLength < y->nameLength ? x->nameLength : y->nameLength;
    int order = memcmp(x->name, y->name, length);
    if (order)
        return order;
    return x->nameLength < y->nameLength ? -1 : x->nameLength > y->nameLength;
}

static char *Fetch_Copy(const char *s, size_t length)
{
    char *copy = malloc(length + 1);
    if (copy) {
        memcpy(copy, s, length);
        copy[length] = '\0';
    }
    return copy;
}

/* The answer's headers as CoD2x hands them over: [name, value, name, value, ...]
   sorted by name (case counts), a name sent twice keeps its last value, and
   only the first 30 lines are read. */
static void Fetch_AddHeaders(const char *raw)
{
    FetchHeader headers[FETCH_MAX_HEADERS];
    int count = 0;
    const char *line = raw ? strchr(raw, '\n') : NULL;
    if (line) ++line; /* The transport returns the first complete response. */

    while (line && *line) {
        const char *end = strchr(line, '\n');
        size_t length = end ? (size_t)(end - line) : strlen(line);
        if (length && line[length - 1] == '\r') --length;
        const char *colon = memchr(line, ':', length);
        if (colon && colon != line && count < FETCH_MAX_HEADERS) {
            const char *value = colon + 1, *valueEnd = line + length;
            while (value < valueEnd && (*value == ' ' || *value == '\t'))
                ++value;
            while (valueEnd > value && (valueEnd[-1] == ' ' || valueEnd[-1] == '\t'))
                --valueEnd;
            headers[count].name = line;
            headers[count].nameLength = (size_t)(colon - line);
            headers[count].value = value;
            headers[count].valueLength = (size_t)(valueEnd - value);
            ++count;
        }
        line = end ? end + 1 : NULL;
    }
    /* Stable for equal names, so the later one is last and wins below. */
    for (int i = 1; i < count; ++i) {
        FetchHeader item = headers[i];
        int j = i - 1;
        while (j >= 0 && Fetch_CompareHeaders(&headers[j], &item) > 0) {
            headers[j + 1] = headers[j];
            --j;
        }
        headers[j + 1] = item;
    }

    Scr_MakeArray();
    for (int i = 0; i < count; ++i) {
        char *name, *value;
        if (i + 1 < count && !Fetch_CompareHeaders(&headers[i], &headers[i + 1]))
            continue;
        name = Fetch_Copy(headers[i].name, headers[i].nameLength);
        value = Fetch_Copy(headers[i].value, headers[i].valueLength);
        Scr_AddString(name ? name : "");
        Scr_AddArray();
        Scr_AddString(value ? value : "");
        Scr_AddArray();
        free(name);
        free(value);
    }
}

static void Fetch_Error(ScriptFetch *fetch, const char *error)
{
    if (Script_ScopeDropped(&fetch->scope))
        return;
    if (fetch->onError && GScr_Cod2xScopeCallable(&fetch->scope)) {
        Scr_AddString(error);
        GScr_Cod2xRunCallback(fetch->onError, 1);
    } else {
        Com_Printf("HTTP error while fetching %s: %s\n", fetch->url, error);
    }
}

static void Fetch_Free(ScriptFetch *fetch)
{
    free(fetch->url);
    free(fetch);
}

static void Fetch_Done(void *context, const Cod2xHttpResponse *response)
{
    ScriptFetch *fetch = context;
    if (!Script_ScopeDropped(&fetch->scope))
        --fetchPending;
    if (response->error[0]) {
        Fetch_Error(fetch, !strcmp(response->error, "Response too large") ? "MG_MAX_RECV_SIZE" : response->error);
    } else if (fetch->onDone && GScr_Cod2xScopeCallable(&fetch->scope)) {
        /* onDone(status, body, headers) */
        Fetch_AddHeaders(response->headers);
        Scr_AddString(response->body);
        Scr_AddInt(response->status);
        GScr_Cod2xRunCallback(fetch->onDone, 3);
    }
    Fetch_Free(fetch);
}

/* http_fetch(url, method, data, headers, timeout, onDone, onError): headers are
   lines joined by "\r\n"; timeout is in milliseconds for the whole request
   (0 or less: none). Nothing is returned; the answer comes later. */
void GScr_Cod2xHttpFrame(void)
{
    Cod2x_HttpFrameFor(Fetch_Done);
}

static void GScr_Cod2xHttpFetch(void)
{
    const char *url, *method, *data, *headers;
    int timeout, onDone, onError;
    ScriptFetch *fetch;
    Cod2xHttpRequest request;

    if (Scr_GetNumParam() != 7) {
        Scr_Error(va("http_fetch: invalid number of parameters, expected 7, got %d\n", Scr_GetNumParam()));
        Scr_AddUndefined();
        return;
    }
    url = Scr_GetString(0);
    method = Scr_GetString(1);
    data = Scr_GetString(2);
    headers = Scr_GetString(3);
    timeout = Scr_GetInt(4);
    onDone = Scr_GetFunc(5);
    onError = Scr_GetFunc(6);

    /* Only now: the checks above end the call with a script error. */
    fetch = calloc(1, sizeof(*fetch));
    if (!fetch)
        return;
    fetch->onDone = onDone;
    fetch->onError = onError;
    fetch->url = Fetch_Copy(url, strlen(url));
    GScr_Cod2xScopeNow(&fetch->scope);
    ++fetchPending;

    memset(&request, 0, sizeof(request));
    request.method = method;
    request.url = url;
    request.headers = headers;
    request.body = data;
    request.bodyLength = strlen(data);
    request.timeoutMs = timeout > 0 ? timeout : 0;
    request.connectTimeoutMs = timeout > 0 ? 5000 : 0;
    request.maxReceive = FETCH_MAX_RECEIVE;

    /* CoD2x answers these at once, from inside the call. */
    if (!fetch->url || !Cod2x_HttpValidUrl(url) || !Cod2x_HttpStart(&request, Fetch_Done, fetch)) {
        --fetchPending;
        Fetch_Error(fetch, fetch->url && !Cod2x_HttpValidUrl(url) ? "Invalid URL" : "Failed to connect");
        Fetch_Free(fetch);
    }
}

#if COD2_X64
/* ---- websocket_connect, websocket_sendText, websocket_close ---------------- */

#define WEBSOCKET_MAX_CLIENTS 16

typedef struct {
    Cod2xWebSocket *ws;
    int connected; /* opened and not closed yet, as the callbacks have seen it */
    int onConnect, onMessage, onClose, onError;
    Cod2xScriptScope scope;
} ScriptWebSocket;

static ScriptWebSocket webSockets[WEBSOCKET_MAX_CLIENTS];

static void WebSocket_Deliver(int index)
{
    ScriptWebSocket *slot = &webSockets[index];
    Cod2xWebSocketEvent event;
    while (slot->ws && Cod2x_WebSocketNextEvent(slot->ws, &event)) {
        int callable = GScr_Cod2xScopeCallable(&slot->scope);
        switch (event.type) {
        case COD2X_WS_OPEN:
            slot->connected = 1;
            Com_DPrintf("WebSocket client #%d connected.\n", index);
            if (slot->onConnect && callable)
                GScr_Cod2xRunCallback(slot->onConnect, 0);
            break;
        case COD2X_WS_MESSAGE:
            if (slot->onMessage && callable) {
                Scr_AddString(event.text ? event.text : "");
                GScr_Cod2xRunCallback(slot->onMessage, 1);
            }
            break;
        case COD2X_WS_CLOSE:
            slot->connected = 0;
            Com_DPrintf("WebSocket client #%d disconnected, isClosedByRemote: %d, isFullyDisconnected: %d\n", index,
                        event.closedByRemote, event.fullyDisconnected);
            /* onClose(isClosedByRemote, isFullyDisconnected) */
            if (slot->onClose && callable) {
                Scr_AddBool(event.fullyDisconnected);
                Scr_AddBool(event.closedByRemote);
                GScr_Cod2xRunCallback(slot->onClose, 2);
            }
            break;
        case COD2X_WS_ERROR:
            if (slot->onError && callable) {
                Scr_AddString(event.text ? event.text : "");
                GScr_Cod2xRunCallback(slot->onError, 1);
            }
            break;
        }
        free(event.text);
    }
}

static void WebSocket_Free(int index)
{
    Cod2x_WebSocketFree(webSockets[index].ws);
    memset(&webSockets[index], 0, sizeof(webSockets[index]));
}

/* Every frame: the connections' news, and closed ones give their slot back. */
void GScr_Cod2xWebSocketFrame(void)
{
    for (int i = 0; i < WEBSOCKET_MAX_CLIENTS; ++i) {
        if (!webSockets[i].ws)
            continue;
        WebSocket_Deliver(i);
        if (webSockets[i].ws && Cod2x_WebSocketFinished(webSockets[i].ws))
            WebSocket_Free(i);
    }
}

/* websocket_connect(url, headers, onConnect, onMessage, onClose, onError
   [, reconnectDelayMs, pingIntervalMs]): the connection's number (0-15), or
   -1. Both delays count only when both are given (2000 and 15000 otherwise). */
static void GScr_Cod2xWebSocketConnect(void)
{
    unsigned int count = Scr_GetNumParam();
    unsigned int reconnectMs = 2000, pingMs = 15000;
    const char *url, *headers;
    int index = -1, onConnect, onMessage, onClose, onError;
    Cod2xWebSocket *ws;

    if (count < 6) {
        Scr_Error(va("websocket_connect: not enough parameters, expected 6, got %u", count));
        Scr_AddInt(-1);
        return;
    }
    for (int i = 0; i < WEBSOCKET_MAX_CLIENTS && index < 0; ++i)
        if (!webSockets[i].ws)
            index = i;
    if (index < 0) {
        Scr_Error("No free websocket client slots available.");
        Scr_AddInt(-1);
        return;
    }
    url = Scr_GetString(0);
    headers = Scr_GetString(1);
    onConnect = Scr_GetFunc(2);
    onMessage = Scr_GetFunc(3);
    onClose = Scr_GetFunc(4);
    onError = Scr_GetFunc(5);
    if (count >= 8) {
        reconnectMs = (unsigned int)Scr_GetInt(6);
        pingMs = (unsigned int)Scr_GetInt(7);
    }
    ws = Cod2x_WebSocketConnect(url, headers, reconnectMs, pingMs);
    if (!ws) {
        Scr_AddInt(-1);
        return;
    }
    webSockets[index].ws = ws;
    webSockets[index].connected = 0;
    webSockets[index].onConnect = onConnect;
    webSockets[index].onMessage = onMessage;
    webSockets[index].onClose = onClose;
    webSockets[index].onError = onError;
    GScr_Cod2xScopeNow(&webSockets[index].scope);
    Scr_AddInt(index);
}

static int WebSocket_Index(int index)
{
    return index >= 0 && index < WEBSOCKET_MAX_CLIENTS && webSockets[index].ws;
}

/* websocket_sendText(id, message): false when it is not open. */
static void GScr_Cod2xWebSocketSendText(void)
{
    unsigned int count = Scr_GetNumParam();
    int index;
    const char *message;
    if (count < 2) {
        Scr_Error(va("websocket_sendText: not enough parameters, expected 2, got %u", count));
        Scr_AddBool(0);
        return;
    }
    index = Scr_GetInt(0);
    message = Scr_GetString(1);
    if (!WebSocket_Index(index)) {
        Scr_AddBool(0);
        return;
    }
    Scr_AddBool(Cod2x_WebSocketSendText(webSockets[index].ws, message));
}

/* websocket_close(id): closes it for good. */
static void GScr_Cod2xWebSocketClose(void)
{
    int index;
    if (Scr_GetNumParam() < 1) {
        Scr_AddBool(0);
        return;
    }
    index = Scr_GetInt(0);
    if (!WebSocket_Index(index)) {
        Scr_AddBool(0);
        return;
    }
    Cod2x_WebSocketClose(webSockets[index].ws);
    Scr_AddBool(1);
}

#endif

/* ---- map changes and shutdown --------------------------------------------- */

/* After the mod's StopGameType callback. Answers to http_fetch still on their
   way get a second on shutdown (frames no longer run). Connections end with a
   full map change or shutdown: they are closed, their close callbacks run
   (on shutdown for up to a second), and then they are forgotten. A round
   restart that keeps the players' data keeps them. */
void GScr_Cod2xNetBeforeMapChange(int shutdown)
{
#if COD2_X64
    int complete = !level.savepersist, any;
#endif

    for (int waited = 0; shutdown && fetchPending > 0 && waited < 1000; waited += 10) {
        Cod2x_HttpFrameFor(Fetch_Done);
        if (fetchPending > 0)
            Cod2x_Sleep(10);
    }
    if (shutdown) {
        Cod2x_HttpFrameFor(Fetch_Done);
        Cod2x_HttpCancelFor(Fetch_Done);
    }
#if COD2_X64
    if (!complete && !shutdown)
        return;
    for (int i = 0; i < WEBSOCKET_MAX_CLIENTS; ++i) {
        if (!webSockets[i].ws)
            continue;
        Cod2x_WebSocketClose(webSockets[i].ws);
        Cod2x_Sleep(10);
        WebSocket_Deliver(i);
    }
    /* Upstream polls each active slot, rather than sharing one aggregate
       shutdown deadline between all connections. */
    for (int round = 0; shutdown && round < 10; ++round) {
        any = 0;
        for (int i = 0; i < WEBSOCKET_MAX_CLIENTS; ++i) {
            if (!webSockets[i].ws || Cod2x_WebSocketFinished(webSockets[i].ws))
                continue;
            any = 1;
            Cod2x_Sleep(100);
            WebSocket_Deliver(i);
        }
        if (!any)
            break;
    }
    for (int i = 0; i < WEBSOCKET_MAX_CLIENTS; ++i)
        if (webSockets[i].ws)
            WebSocket_Free(i);
#endif
}

void GScr_Cod2xDropCallbacks(void)
{
    fetchPending = 0;
    ++scriptGeneration;
#if COD2_FEATURE_SCRIPT_HTTP
    /* Cancellation has completed. Free its contexts now, after invalidating
       the old handles, even if shutdown is the final frame. */
    Cod2x_HttpFrameFor(Fetch_Done);
#endif
}

#if COD2_X64 && defined(DEBUG) && DEBUG
extern int Cmd_Argc(void);
extern const char *Cmd_Argv(int index);
extern void Cmd_AddCommand(const char *name, void (*function)(void));

/* Upstream leaves its diagnostic socket's poll call disabled. Reconnect can
   prepare it, but no handshake or send completes. Keep this separate from the
   functioning script websocket clients above. */
static void GScr_Cod2xDebugWebSocketCommand(void)
{
    if (Cmd_Argc() < 2)
        return;
    const char *command = Cmd_Argv(1);
    if (!I_stricmp(command, "send")) {
        if (!Cmd_Argv(2)[0])
            Com_Printf("Please provide a message to send.\n");
        else
            Com_Printf("Failed to send message, websocket not connected.\n");
    } else if (!I_stricmp(command, "close")) {
        Com_Printf("WebSocket connection closed.\n");
    } else if (!I_stricmp(command, "reconnect")) {
        Com_Printf("WebSocket connection reconnecting...\n");
    } else {
        Com_Printf("Unknown match command: %s\n", command);
    }
}

void GScr_Cod2xDebugInit(void)
{
    Cmd_AddCommand("ws", GScr_Cod2xDebugWebSocketCommand);
}

/* Developer script probes use the same value conversion and callback API as
   game scripts. They are deliberately absent from release builtin tables. */
extern void Com_Error(errorParm_t code, const char *fmt, ...);
extern float Scr_GetFloat(unsigned int index);
extern void Scr_GetVector(unsigned int index, float *value);
extern const char *Scr_GetIString(unsigned int index);
extern void Scr_AddFloat(float value);
extern void Scr_AddVector(const float *value);
extern serverStatic_t svs;

void GScr_Cod2xTestPlayerGetName(scr_entref_t ref)
{
    if (ref.entnum >= 64) {
        Scr_Error(va("entity %d is not a player", ref.entnum));
        Scr_AddUndefined();
        return;
    }
    Scr_AddString(svs.clients[ref.entnum].name);
}

static void GScr_Cod2xTestUndefined(void) { Scr_AddUndefined(); }
static void GScr_Cod2xTestBool(void) { Scr_AddBool(Scr_GetInt(0)); }
static void GScr_Cod2xTestInt(void) { Scr_AddInt(Scr_GetInt(0)); }
static void GScr_Cod2xTestFloat(void) { Scr_AddFloat(Scr_GetFloat(0)); }
static void GScr_Cod2xTestString(void) { Scr_AddString(Scr_GetString(0)); }
static void GScr_Cod2xTestVector(void)
{
    vec3_t value;
    Scr_GetVector(0, value);
    Scr_AddVector(value);
}
static void GScr_Cod2xTestArray(void)
{
    Scr_MakeArray();
    for (int value = 10; value <= 30; value += 10) {
        Scr_AddInt(value);
        Scr_AddArray();
    }
}
static void GScr_Cod2xTestAllOk(void)
{
    const char *value = Scr_GetString(0);
    if (strcmp(value, "all ok"))
        Com_Error(ERR_DROP, "gsc_test_allOk: expected 'all ok', got '%s'", value);
    Com_Printf("============================\nCoD2x: GSC test OK\n============================\n");
}
static void GScr_Cod2xTestGetAll(void)
{
    unsigned int count = Scr_GetNumParam();
    if (count < 7)
        Com_Error(ERR_DROP, "gsc_test_getAll: not enough parameters, expected 7, got %u", count);
    int boolean = Scr_GetInt(0), integer = Scr_GetInt(1);
    float number = Scr_GetFloat(2);
    const char *string = Scr_GetString(3), *localized = Scr_GetIString(4);
    vec3_t vector;
    Scr_GetVector(5, vector);
    int callback = Scr_GetFunc(6);
    if (!boolean) Com_Error(ERR_DROP, "gsc_test_getAll: boolValue is false");
    if (integer != 1) Com_Error(ERR_DROP, "gsc_test_getAll: intValue is not 1");
    if (number != 2.222f) Com_Error(ERR_DROP, "gsc_test_getAll: floatValue is not 2.222");
    if (strcmp(string, "variable test string"))
        Com_Error(ERR_DROP, "gsc_test_getAll: stringValue is not 'variable test string'");
    if (strcmp(localized, "Localized text string"))
        Com_Error(ERR_DROP, "gsc_test_getAll: localizedStringValue is not 'Localized text string'");
    if (vector[0] != 1 || vector[1] != 2 || vector[2] != 3)
        Com_Error(ERR_DROP, "gsc_test_getAll: vectorValue is not (1.0, 2.0, 3.0)");
    if (!callback) Com_Error(ERR_DROP, "gsc_test_getAll: paramFunction is NULL");
    GScr_Cod2xRunCallback(callback, 0);
}
#endif

/* ---- the table -------------------------------------------------------------- */

typedef struct {
    const char *name;
    void (*call)(void);
    int developer;
} ScriptFunction;

static const ScriptFunction scriptFunctions[] = {
#if COD2_X64 && defined(DEBUG) && DEBUG
    {"test_returnUndefined", GScr_Cod2xTestUndefined, 0},
    {"test_returnBool", GScr_Cod2xTestBool, 0},
    {"test_returnInt", GScr_Cod2xTestInt, 0},
    {"test_returnFloat", GScr_Cod2xTestFloat, 0},
    {"test_returnString", GScr_Cod2xTestString, 0},
    {"test_returnVector", GScr_Cod2xTestVector, 0},
    {"test_returnArray", GScr_Cod2xTestArray, 0},
    {"test_getAll", GScr_Cod2xTestGetAll, 0},
    {"test_allOk", GScr_Cod2xTestAllOk, 0},
#endif
    {"http_fetch", GScr_Cod2xHttpFetch, 0},
#if COD2_X64
    {"websocket_connect", GScr_Cod2xWebSocketConnect, 0},
    {"websocket_sendText", GScr_Cod2xWebSocketSendText, 0},
    {"websocket_close", GScr_Cod2xWebSocketClose, 0},
    {"matchUploadData", GScr_Cod2xMatchUploadData, 0},
    {"matchSetData", GScr_Cod2xMatchSetData, 0},
    {"matchGetData", GScr_Cod2xMatchGetData, 0},
    {"matchRedownloadData", GScr_Cod2xMatchRedownloadData, 0},
    {"matchClearData", GScr_Cod2xMatchClearData, 0},
    {"matchIsActivated", GScr_Cod2xMatchIsActivated, 0},
    {"matchCancel", GScr_Cod2xMatchCancel, 0},
    {"matchFinish", GScr_Cod2xMatchFinish, 0},
#endif
};

void *GScr_Cod2xGetFunction(const char **name, int *type)
{
    for (size_t i = 0; i < sizeof(scriptFunctions) / sizeof(scriptFunctions[0]); ++i) {
        if (I_stricmp(*name, scriptFunctions[i].name))
            continue;
        *name = scriptFunctions[i].name;
        *type = scriptFunctions[i].developer;
        return (void *)scriptFunctions[i].call;
    }
    return NULL;
}
#endif
