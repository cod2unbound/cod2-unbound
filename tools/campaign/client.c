/* Own the startup order and error boundary in this target only. The common
   implementation keeps the error buffer and clock scale private. */
#include "PC/qcommon/common.c"
#include "com_random.h"

extern void SEH_UpdateLanguageInfo(void);
extern void Sys_InitMainThread(void), Sys_InitStreamThread(void), Dvar_Init(void);
extern void Swap_Init(void), Cbuf_Init(void), Cmd_Init(void), CL_InitKeyCommands(void);
extern void Dvar_SetFromStringByName(const char *, const char *);
#ifndef COD2_DVAR_REGISTER_H
extern const dvar_t *Dvar_RegisterFloat(const char *, float, float, float, int);
extern const dvar_t *Dvar_RegisterBool(const char *, int, int);
#endif
extern void FS_InitFilesystem(void), Com_InitHunkMemory(void), FxMem_Init(void);
extern void Sys_Init(void), Scr_Init(void), XAnimInit(void), DObjInit(void);
extern void CL_InitOnceForAllClients(void), CL_InitRenderer(void), SND_Init(void);
extern const dvar_t *cg_marks, *cg_marksLimit;
extern void CG_InitMarkPolys(void), Com_InitDObj(void);
extern int FX_InitSystem(int);
extern void BG_RegisterDvars(void), CL_Init(void);
extern int Sys_SystemMemoryMB(void);
extern int SpScene(int check, int headless);
extern int SpControlsWrite(void);
extern void SpCheckAudio(int measure, int mixDrive);

int SpFrameLimit(void)
{
    return com_maxfps->current.integer;
}

static void Settings(const char *data, const char *home, int check, int mixDrive)
{
    Dvar_SetFromStringByName("fs_basepath", data);
    Dvar_SetFromStringByName("fs_homepath", home);
    const char *mode = getenv("COD2_CAMPAIGN_R_MODE");
    const char *full = getenv("COD2_CAMPAIGN_R_FULLSCREEN");
    Dvar_SetFromStringByName("r_fullscreen", !check && full ? full : "0");
    Dvar_SetFromStringByName("r_mode", mode ? mode : "1280x720");
    const char *mouse[] = {"sensitivity","m_pitch","m_yaw"};
    const char *values[] = {getenv("COD2_CAMPAIGN_SENSITIVITY"),
                            getenv("COD2_CAMPAIGN_M_PITCH"),getenv("COD2_CAMPAIGN_M_YAW")};
    for (int i = 0; i < 3; ++i)
        if (values[i]) Dvar_SetFromStringByName(mouse[i],values[i]);
    const char *sync = getenv("COD2_CAMPAIGN_SWAP_INTERVAL");
    const char *cap = getenv("COD2_CAMPAIGN_MAXFPS");
    Dvar_SetFromStringByName("r_vsync", "1");
    if (!check && sync && (!strcmp(sync,"0") || !strcmp(sync,"1")))
        Dvar_SetFromStringByName("r_swapInterval",sync);
    Dvar_SetFromStringByName("cl_voice", "0");
    const char *map = getenv("COD2_CAMPAIGN_MAP");
    int measure = check && map && !getenv("COD2_CAMPAIGN_MENU") &&
                  (!strncmp(map,"movie_",6) || !strncmp(map,"slideshow_",10));
    SpCheckAudio(measure,mixDrive);
    const char *volume = getenv("COD2_CAMPAIGN_SND_VOLUME");
    Dvar_SetFromStringByName("snd_volume", check && !measure ? "0" : volume ? volume : "0.5");
    Dvar_RegisterInt("sys_sysMB", Sys_SystemMemoryMB(), 0, 65536, 0);
    com_dedicated = (dvar_t *)Dvar_RegisterInt("dedicated", 0, 0, 0, 0x1040);
    com_maxfps = Dvar_RegisterInt("com_maxfps", 0, 0, 1000, 0x1001);
    if (!check && cap && *cap && strlen(cap) <= 4 && strspn(cap,"0123456789") == strlen(cap) && atoi(cap) <= 1000)
        Dvar_SetFromStringByName("com_maxfps",cap);
    com_developer = Dvar_RegisterInt("developer", 0, 0, 2, 0x1000);
    com_developer_script = Dvar_RegisterBool("developer_script", 0, 0x1000);
    com_logfile = Dvar_RegisterInt("logfile", 0, 0, 2, 0x1000);
    com_statmon = Dvar_RegisterBool("com_statmon", 0, 0x1000);
    com_timescale = Dvar_RegisterFloat("timescale", 1, .001f, 1000, 0x1088);
    com_fixedtime = Dvar_RegisterInt("fixedtime", 0, 0, 1000, 0x1080);
    com_viewlog = Dvar_RegisterInt("viewlog", 0, 0, 2, 0x1080);
    sv_paused = Dvar_RegisterInt("sv_paused", 0, 0, 2, 0x1040);
    cl_paused = Dvar_RegisterInt("cl_paused", 0, 0, 2, 0x1040);
    com_sv_running = Dvar_RegisterBool("sv_running", 0, 0x1040);
    com_animCheck = Dvar_RegisterBool("com_animCheck", 0, 0x1000);
    com_codeTimeScale = 1;
    com_timescaleValue = 1;
}

int SpClient(const char *data, const char *home, int check)
{
    Sys_InitMainThread();
    if (setjmp(*(jmp_buf *)Sys_GetValue(2))) {
        fprintf(stderr, "Campaign stopped: %s\n", com_errorMessage);
        return 1;
    }
    Dvar_Init();
    Sys_Milliseconds();
    Sys_InitStreamThread();
    Swap_Init();
    Cbuf_Init();
    Cmd_Init();
    const char *seed = check && getenv("COD2_CAMPAIGN_DRIVE") ? getenv("COD2_CAMPAIGN_DRIVE_SEED") : NULL;
    Settings(data, home, check, seed != NULL);
    CL_InitKeyCommands();
    FS_InitFilesystem();
    SEH_UpdateLanguageInfo();
    CL_SwitchToLocalClient(0);
    Com_InitHunkMemory();
    FxMem_Init();
    Sys_Init();
    Scr_Init();
    XAnimInit();
    DObjInit();
    CL_InitOnceForAllClients();
    CL_Init();
    BG_RegisterDvars();
#if SP_BROWSER_WINDOW
    fprintf(stderr, "Campaign graphics: WebGL 2, browser material programs with missing shader diagnostics\n");
#elif COD2_LINUX_D3D9
    fprintf(stderr, "Campaign graphics: DXVK Native, installed Direct3D 9 shaders\n");
#elif COD2_WINDOWS_NATIVE
    fprintf(stderr, "Campaign graphics: Direct3D 9, installed HLSL shaders\n");
#else
    const char *cache = getenv("COD2_MAC_SHADER_CACHE");
    if (!cache || !*cache) {
        fprintf(stderr, "Prepare the native shader cache before starting the campaign.\n");
        return 2;
    }
    fprintf(stderr, "Campaign shader cache: %s\n", cache);
#endif
    int headless = check && getenv("COD2_CAMPAIGN_DRIVE") && getenv("COD2_CAMPAIGN_HEADLESS");
    /* CL_InitOnceForAllClients seeds from the clock. In a recorded
       drive, pitch variation can change the tick of a sound notify
       and the order in which the script wakes other threads. */
    if (seed) {
        unsigned value = (unsigned)strtoul(seed,NULL,10);
        fprintf(stderr,"Drive client seed %u\n",value);
#if defined(__EMSCRIPTEN__)
        Com_WebSeedRandom(value);
#elif defined(COD2_X64)
        Com_CrtSrand(value);
#else
        srand(value);
#endif
    }
    if (!headless) CL_InitRenderer();
    SND_Init();
    Com_InitDObj();
    cg_marks = Dvar_RegisterBool("cg_marks", 1, 0x1001);
    cg_marksLimit = Dvar_RegisterInt("cg_marksLimit", 1024, 1, 1024, 0x1001);
    CG_InitMarkPolys();
    if (!headless) FX_InitSystem(1);
    int result = SpScene(check,headless);
    if (!SpControlsWrite()) fprintf(stderr,"Could not save campaign options.\n");
    return result;
}
