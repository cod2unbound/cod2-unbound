#include "common_types.h"
#include "cl_demo_control.h"
#include "PC/cgame_mp/cg_demo_bar.h"
#include "PC/cgame_mp/cg_demo_camera.h"
#include "cl_demo_seek.h"

#include <limits.h>
#include <stdint.h>
#include <string.h>

extern clientConnection_t clientConnections[1];
extern clientActive_t clients[1];
extern clientStatic_t cls;
extern int Cmd_Argc(void);
extern char *Cmd_Argv(int arg);
extern void Cmd_AddCommand(const char *name, void (*command)(void));
extern void Cmd_RemoveCommand(const char *name);
extern void Com_Printf(const char *fmt, ...);
extern void Cbuf_AddText(const char *text);
extern void Dvar_SetStringByName(const char *name, const char *value);
extern void CL_DemoCompleted(void);

enum { DEMO_TIME_UNITS = 20 };

demoControl_t cl_demoControl;

int CL_DemoControlAllowed(void)
{
    if (!clientConnections[0].demoplaying) {
        Com_Printf("%s only works during recording playback.\n", Cmd_Argv(0));
        return 0;
    }
    if (clientConnections[0].isTimeDemo) {
        Com_Printf("%s is unavailable during timedemo.\n", Cmd_Argv(0));
        return 0;
    }
    return 1;
}

void CL_DemoControlStart(void)
{
    if (cl_demoControl.active)
        return;

    cl_demoControl.active = 1;
    cl_demoControl.speed = DEMO_TIME_UNITS;
    if (clientConnections[0].state == CA_ACTIVE) {
        cl_demoControl.targetTime = clients[0].serverTime;
        cl_demoControl.lastRealtime = cls.realtime;
        cl_demoControl.clockStarted = 1;
    }
}

static void CL_DemoPause_f(void)
{
    if (!CL_DemoControlAllowed())
        return;
    CL_DemoControlStart();
    cl_demoControl.paused = !cl_demoControl.paused;
    cl_demoControl.lastRealtime = cls.realtime;
    cl_demoControl.pendingSteps = 0;
}

static void CL_DemoSpeed_f(void)
{
    static const struct {
        const char *name;
        unsigned int speed;
    } rates[] = {
        { "0.1", 2 }, { "0.25", 5 }, { "0.5", 10 },
        { "1", 20 }, { "2", 40 }, { "4", 80 },
    };

    if (!CL_DemoControlAllowed())
        return;
    if (Cmd_Argc() == 2) {
        const char *arg = Cmd_Argv(1);
        for (unsigned int i = 0; i < sizeof(rates) / sizeof(rates[0]); ++i) {
            if (strcmp(arg, rates[i].name) == 0) {
                CL_DemoControlStart();
                cl_demoControl.speed = rates[i].speed;
                return;
            }
        }
    }
    Com_Printf("Usage: demo_speed <0.1|0.25|0.5|1|2|4>\n");
}

static void CL_DemoStep_f(void)
{
    if (!CL_DemoControlAllowed())
        return;
    CL_DemoControlStart();
    cl_demoControl.paused = 1;
    if (cl_demoControl.pendingSteps < UINT_MAX)
        ++cl_demoControl.pendingSteps;
}

/* Whether `demo` came from the command line of the program, as the launchers give it. */
static int startedWithGame;

void CL_DemoStarted(int withGame)
{
    startedWithGame = withGame;
}

/* Back to where the recording was started from: out of the game, or its main menu, as when a recording ends by
 * itself. `disconnect` would put its error box over the menu. */
static void CL_DemoLeave_f(void)
{
    if (!CL_DemoControlAllowed())
        return;
    if (startedWithGame) {
        Cbuf_AddText("quit\n");
        return;
    }
    Dvar_SetStringByName("nextdemo", ""); /* leaving is not the end of the recording */
    CL_DemoCompleted();
}

void CL_DemoControlRegisterCommands(void)
{
    Cmd_AddCommand("demo_pause", CL_DemoPause_f);
    Cmd_AddCommand("demo_speed", CL_DemoSpeed_f);
    Cmd_AddCommand("demo_step", CL_DemoStep_f);
    Cmd_AddCommand("demo_leave", CL_DemoLeave_f);
    CL_DemoCameraRegisterCommands();
    CL_DemoSeekRegisterCommands();
}

void CL_DemoControlRemoveCommands(void)
{
    Cmd_RemoveCommand("demo_pause");
    Cmd_RemoveCommand("demo_speed");
    Cmd_RemoveCommand("demo_step");
    Cmd_RemoveCommand("demo_leave");
    CL_DemoCameraRemoveCommands();
    CL_DemoSeekRemoveCommands();
}

void CL_DemoControlReset(void)
{
    CL_DemoBarReset();
    CL_DemoSeekReset();
    cl_demoControl = (demoControl_t){ 0 };
}

int CL_DemoControlAdvance(int realtime, int nextSnapshotTime, int frozen)
{
    demoControl_t *control = &cl_demoControl;
    if (!control->clockStarted) {
        control->targetTime = nextSnapshotTime;
        control->lastRealtime = realtime;
        control->remainder = 0;
        control->clockStarted = 1;
    }

    if (control->justSought) {
        control->justSought = 0;
        control->lastRealtime = realtime;
    }

    /* Client realtime retains the engine's timescale and avidemo pacing. */
    const unsigned int elapsed = (unsigned int)realtime - (unsigned int)control->lastRealtime;
    control->lastRealtime = realtime;
    if (frozen)
        return control->targetTime;

    if (control->pendingSteps) {
        --control->pendingSteps;
        control->targetTime = nextSnapshotTime;
        control->remainder = 0;
    } else if (!control->paused) {
        const uint64_t units = (uint64_t)elapsed * control->speed + control->remainder;
        const int64_t target = (int64_t)control->targetTime + (int64_t)(units / DEMO_TIME_UNITS);
        control->targetTime = target > INT_MAX ? INT_MAX : (int)target;
        control->remainder = units % DEMO_TIME_UNITS;
    }
    return control->targetTime;
}

float CL_DemoControlAudioRate(void)
{
    if (!cl_demoControl.active)
        return 1.0f;
    if (cl_demoControl.seeking ||
        cl_demoControl.speed < DEMO_TIME_UNITS / 2 || cl_demoControl.speed > DEMO_TIME_UNITS * 2)
        return 0.0f;
    return (float)cl_demoControl.speed / DEMO_TIME_UNITS;
}

int CL_DemoControlAudioPaused(void)
{
    return cl_demoControl.active && cl_demoControl.paused;
}
