#if defined(COD2_CODX) && COD2_CODX
#include "common_types.h"
#include "cod2x.h"
#if COD2_HOSTED
#include "PC/cgame_mp/cg_cod2x_spectator.h"
#include "cod2x_policy.h"
#include "cod2x_features.h"
#endif
#if defined(COD2_X64) && COD2_X64 && !defined(DEDICATED)
#include "cod2x_features.h"
#include "cod2x_policy.h"
#include <stdlib.h>
#endif
#if defined(COD2_X64) && COD2_X64 && defined(DEDICATED)
#include "cod2x_pose.h"
#endif
#include <string.h>
#if COD2_RECONCILED
#include <stdio.h>
#include <strings.h>
#endif

extern const dvar_t *Dvar_RegisterInt(const char *, int, int, int, unsigned short);
extern const dvar_t *Dvar_RegisterBool(const char *, unsigned char, unsigned short);
extern const dvar_t *Dvar_RegisterString(const char *, const char *, unsigned short);
extern const dvar_t *Dvar_FindVar(const char *);
extern void Dvar_SetInt(const dvar_t *, int);
extern void Dvar_SetBool(const dvar_t *, unsigned char);
extern void Dvar_SetString(const dvar_t *, const char *);
extern void Com_Printf(const char *, ...);

static const dvar_t *cod2x_game, *cod2x_competitive;
static const dvar_t *cod2x_revision, *cod2x_identity;
static char cod2x_hwid[33];
static int cod2x_playing, cod2x_demo;
#if COD2_RECONCILED
static int cod2x_serverActive, cod2x_remotePolicy, cod2x_dedicated;

int Cod2x_HostRevision(void)
{
#if defined(COD2_CODX_147) && COD2_CODX_147
    return 7;
#else
    return COD2X_REVISION;
#endif
}
#endif
#if COD2_RECONCILED
const char *Cod2x_HostRelease(void)
{
#if defined(COD2_CODX_147) && COD2_CODX_147
    return "1.4.7.1-test.1";
#else
    return COD2X_RELEASE;
#endif
}
#endif

int Cod2x_GameVersion(void)
{
#if COD2_RECONCILED
    if (cod2x_serverActive)
        return COD2X_HOST_REVISION;
#endif
    return cod2x_game ? cod2x_game->current.integer : 0;
}

#if COD2_HOSTED
#include "cod2x_runtime/01.inc"
#endif

int Cod2x_Competitive(void)
{
    return cod2x_playing && !cod2x_demo &&
           cod2x_competitive && cod2x_competitive->current.enabled;
}

int Cod2x_FrameFPS(int requested)
{
    return Cod2x_LimitedFPS(requested, Cod2x_Competitive());
}

const char *Cod2x_Hwid(void)
{
    return cod2x_hwid;
}
#if COD2_RECONCILED

static void Cod2x_SharedInit(int dedicated)
{
    if (cod2x_game)
        return;
    cod2x_game = Dvar_RegisterInt("g_cod2x", 0, 0, COD2X_REVISION,
#ifdef DEBUG
                                  0x08);
#else
                                  0x18);
#endif
    cod2x_competitive = Dvar_RegisterBool("g_competitive", 0, dedicated ? 0x1008 : 0x1018);
#if defined(COD2_X64) && COD2_X64
    Dvar_RegisterInt("sv_playerBroadcastLimit", 15, 0, 64, 0x1000);
    Dvar_RegisterBool("g_shotgun_spread_fix", 1, 0x1080);
#if defined(DEBUG) && DEBUG
    extern void GScr_Cod2xDebugInit(void);
    GScr_Cod2xDebugInit();
#endif
#endif
}
#endif

#if defined(COD2_X64) && COD2_X64
void Cod2x_ServerInit(int dedicated)
{
    /* Dedicated startup has no client identity, features, or connection state. */
    Cod2x_SharedInit(dedicated);
    cod2x_dedicated = dedicated;
    if (dedicated) {
        ((dvar_t *)cod2x_game)->domain.integer.min = COD2X_HOST_REVISION;
        ((dvar_t *)cod2x_game)->domain.integer.max = COD2X_HOST_REVISION;
        Dvar_SetInt(cod2x_game, COD2X_HOST_REVISION);
        ((dvar_t *)cod2x_game)->modified = 0;
    }
    /* A server sends what an earlier crash left for CoD2x too (CoD2x linux/exception.cpp). */
    Cod2x_ReportInit();
#if defined(DEDICATED)
    Cod2x_PoseInit();
#endif
}

int Cod2x_ServerActive(void)
{
    return cod2x_serverActive;
}
#endif

#if COD2_RECONCILED
int Cod2x_ServerGameVersion(void)
{
    return cod2x_serverActive ? COD2X_HOST_REVISION : 0;
}
#endif

#if COD2_RECONCILED
void Cod2x_ServerSpawn(void)
{
    Cod2x_SharedInit(0);
    if (!cod2x_serverActive && cod2x_remotePolicy) {
        Dvar_SetBool(cod2x_competitive, 0);
    }
    cod2x_remotePolicy = 0;
    cod2x_serverActive = 1;
    ((dvar_t *)cod2x_game)->domain.integer.min = COD2X_HOST_REVISION;
    ((dvar_t *)cod2x_game)->domain.integer.max = COD2X_HOST_REVISION;
    Dvar_SetInt(cod2x_game, COD2X_HOST_REVISION);
}

void Cod2x_ServerShutdown(void)
{
    cod2x_serverActive = 0;
    cod2x_remotePolicy = 0;
    if (cod2x_game && !cod2x_dedicated) {
        ((dvar_t *)cod2x_game)->domain.integer.min = 0;
        ((dvar_t *)cod2x_game)->domain.integer.max = COD2X_REVISION;
        Dvar_SetInt(cod2x_game, 0);
    }
}

int Cod2x_SetClientDvar(const char *name, const char *value)
{
    extern void Dvar_SetFromStringByName(const char *, const char *);
    if (strcasecmp(name, "g_cod2x") && strcasecmp(name, "g_competitive"))
        return 0;
    /* A listen client receives systeminfo/reliable commands in the same process
       as its host. Only remote sessions may change the shared policy view. */
    if (!cod2x_serverActive) {
        cod2x_remotePolicy = 1;
        Dvar_SetFromStringByName(name, value);
    }
    return 1;
}
#endif

void Cod2x_Init(void)
{
    /* NOWRITE allows internal server updates, blocks console/config changes.
       CoD2x src/shared/game.cpp:14, src/shared/server.cpp:1313-1315. */
#if COD2_RECONCILED
    Cod2x_SharedInit(0);
#else
    cod2x_game = Dvar_RegisterInt("g_cod2x", 0, 0, COD2X_REVISION, 0x18);
    cod2x_competitive = Dvar_RegisterBool("g_competitive", 0, 0x1018);
#endif
    cod2x_revision = Dvar_RegisterInt("protocol_cod2x", COD2X_REVISION, COD2X_REVISION, COD2X_REVISION, 0x42);
    Dvar_RegisterString("cl_cod2x_version", COD2X_VERSION, 0x40);
#if defined(COD2_X64) && COD2_X64 && !defined(DEDICATED)
    /* CoD2x src/mss32/hwid.cpp:1028-1041: without an identity the game asks to
       retry or exits. */
    while (!Cod2x_ReadMachineHwid(cod2x_hwid)) {
        unsigned int code;
        const char *error = Cod2x_HwidError(&code);
        if (!Sys_Cod2xHwidRetry(code, error))
            exit(1);
    }
#elif COD2_HOSTED
    Cod2x_WebIdentity();
#else
    if (!Cod2x_ReadMachineHwid(cod2x_hwid))
        Com_Printf("CoD2x: machine identity unavailable; CoD2x servers will reject this client.\n");
#endif
    /* USERINFO | NOWRITE, as in CoD2x mss32/hwid.cpp: only the engine sets them. */
#if defined(COD2_X64) && COD2_X64
    Dvar_RegisterInt("cl_hwid", Cod2x_ShortHwid(), (int)0x80000000u, 0x7fffffff, 0x12);
#endif
    cod2x_identity = Dvar_RegisterString("cl_hwid2", cod2x_hwid, 0x12);
#if defined(COD2_X64) && COD2_X64 && !defined(DEDICATED)
    Cod2x_FeaturesInit();
#elif COD2_HOSTED
    CG_Cod2xSpectatorInit();
    CG_Cod2xRadarInit();
    Cod2x_InitHudControls();
    Cod2x_InitClientControls();
    Cod2x_RegisterProcessedList();
#endif
#if defined(COD2_X64) && COD2_X64
    /* Sends what an earlier crash left for CoD2x (CoD2x exception_init). */
    Cod2x_ReportInit();
#endif
}

#if defined(COD2_X64) && COD2_X64
/* As CoD2x's crash report writes a dvar: true/false, %.4f, the string, or the integer. */
int Cod2x_DvarText(const char *name, char *value, size_t size)
{
    const dvar_t *dvar = Dvar_FindVar(name);
    if (!dvar)
        return 0;
    switch (dvar->type) {
    case 0:
        snprintf(value, size, "%s", dvar->current.enabled ? "true" : "false");
        break;
    case 1:
        snprintf(value, size, "%.4f", dvar->current.value);
        break;
    case 7:
        snprintf(value, size, "%s", dvar->current.string ? dvar->current.string : "");
        break;
    default:
        snprintf(value, size, "%d", dvar->current.integer);
        break;
    }
    return 1;
}

/* A dvar's value in CoD2x's Windows report form: an enum with its name,
   "<not registered>" for a missing dvar. */
int Cod2x_DvarTextNamed(const char *name, char *value, size_t size)
{
    const dvar_t *dvar = Dvar_FindVar(name);
    if (!dvar) {
        snprintf(value, size, "<not registered>");
        return 0;
    }
    if (dvar->type == 6 && dvar->domain.enumeration.strings && dvar->current.integer >= 0 &&
        dvar->current.integer < dvar->domain.enumeration.stringCount) {
        snprintf(value, size, "%s (%d)", dvar->domain.enumeration.strings[dvar->current.integer],
                 dvar->current.integer);
    } else if (dvar->type == 7) {
        snprintf(value, size, "%s", dvar->current.string ? dvar->current.string : "<null>");
    } else if (dvar->type == 0 || dvar->type == 1 || dvar->type == 5 || dvar->type == 6) {
        Cod2x_DvarText(name, value, size);
    } else {
        snprintf(value, size, "<type %d>", (int)dvar->type);
    }
    return 1;
}
#endif

void Cod2x_PrepareConnect(void)
{
    /* A previous server may have used an internal cvar command. Always send
       this machine's identity and the implemented revision on a new connection. */
    Dvar_SetInt(cod2x_revision, COD2X_REVISION);
#if COD2_HOSTED
    Cod2x_WebIdentity();
#endif
    Dvar_SetString(cod2x_identity, cod2x_hwid);
}

/* competitive.cpp restores fixed lower limits, not the domains present on entry.
   Network upper limits survive both transitions; only FPS and booleans replace
   their upper bound. Applied values remain after the restrictions are lifted. */
static struct {
    const char *name;
    int min, max, value, restoredMin;
    int boolean;
    const dvar_t *var;
} cod2x_settings[] = {
    { .name = "com_maxfps", .min = 125, .max = 250, .value = 250 },
    { .name = "rate", .min = 25000, .value = 25000, .restoredMin = 1000 },
    { .name = "snaps", .min = 40, .value = 40, .restoredMin = 1 },
    { .name = "cl_maxpackets", .min = 125, .value = 125, .restoredMin = 10 },
    { .name = "sc_enable", .value = 0, .boolean = 1 },
    { .name = "fx_sort", .min = 1, .max = 1, .value = 1, .boolean = 1 },
    { .name = "mss_q3fs", .min = 1, .max = 1, .value = 1, .boolean = 1 }
};

void Cod2x_Frame(int active, int demo)
{
    unsigned int i;
    int competitive;
    cod2x_playing = active;
    cod2x_demo = demo;
#if defined(COD2_X64) && COD2_X64 && !defined(DEDICATED)
    Cod2x_FeaturesFrame(active, demo);
#endif
    if (!cod2x_competitive || !cod2x_competitive->modified)
        return;
    ((dvar_t *)cod2x_competitive)->modified = 0;
    if (demo)
        Dvar_SetBool(cod2x_competitive, 0);
    competitive = cod2x_competitive->current.enabled;
    /* CoD2x src/mss32/competitive.cpp:54-135. */
    for (i = 0; i < sizeof(cod2x_settings) / sizeof(cod2x_settings[0]); ++i) {
        dvar_t *var;
        if (!cod2x_settings[i].var)
            cod2x_settings[i].var = Dvar_FindVar(cod2x_settings[i].name);
        if (!cod2x_settings[i].var)
            continue;
        var = (dvar_t *)cod2x_settings[i].var;
        if (competitive) {
            {
                if (cod2x_settings[i].boolean)
                    var->type = 5; /* DVAR_TYPE_INT */
                var->domain.integer.min = cod2x_settings[i].min;
                if (i == 0 || cod2x_settings[i].boolean)
                    var->domain.integer.max = cod2x_settings[i].max;
                if (i == 0 ? (var->current.integer < 125 || var->current.integer > 250)
                           : var->current.integer != cod2x_settings[i].value)
                    Dvar_SetInt(var, cod2x_settings[i].value);
            }
        } else if (cod2x_settings[i].var) {
            var = (dvar_t *)cod2x_settings[i].var;
            var->domain.integer.min = cod2x_settings[i].restoredMin;
            if (i == 0)
                var->domain.integer.max = 1000;
            if (cod2x_settings[i].boolean)
                var->type = 0; /* DVAR_TYPE_BOOL */
            cod2x_settings[i].var = 0;
        }
    }
}

void Cod2x_Disconnect(void)
{
    if (cod2x_competitive)
        Dvar_SetBool(cod2x_competitive, 0);
    Cod2x_Frame(0, 0);
#if ((defined(COD2_X64) && COD2_X64) || defined(__EMSCRIPTEN__)) && !defined(DEDICATED)
    Cod2x_IwdSystemInfo("");
#endif
#if COD2_RECONCILED
    cod2x_remotePolicy = 0;
    if (cod2x_serverActive || cod2x_dedicated)
        return;
#endif
    if (cod2x_game)
        Dvar_SetInt(cod2x_game, 0);
}
#endif
