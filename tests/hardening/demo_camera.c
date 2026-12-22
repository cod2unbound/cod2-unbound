#include "common_types.h"
#include "PC/cgame_mp/cg_demo_camera.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

clientConnection_t clientConnections[1];
clientActive_t clients[1];
clientStatic_t cls;
cg_t cgArray[1];
_Alignas(cgs_t) unsigned char cgsArray[sizeof(cgs_t)];
static centity_t entities[64];
centity_t *cg_entities = entities;
static snapshot_t snapshot;
static int wall_time;
static float world_max = 100.0f;
static dvar_t sensitivity_dvar, pitch_dvar, yaw_dvar;
const dvar_t *cl_sensitivity = &sensitivity_dvar, *m_pitch = &pitch_dvar, *m_yaw = &yaw_dvar;
static dvar_t server_running;
const dvar_t *com_sv_running = &server_running;
static void (*camera)(void), (*follow)(void);
static const char *args[2];
static int diagnostics;

int Cmd_Argc(void) { return 2; }
char *Cmd_Argv(int arg) { return (char *)args[arg]; }
void Cmd_AddCommand(const char *name, void (*command)(void))
{
    if (!strcmp(name, "demo_camera"))
        camera = command;
    if (!strcmp(name, "demo_follow"))
        follow = command;
}
void Cmd_RemoveCommand(const char *name) { (void)name; }
void Com_Printf(const char *fmt, ...) { (void)fmt; ++diagnostics; }
int I_stricmp(const char *a, const char *b) { return strcasecmp(a, b); }

int Sys_Milliseconds(void) { return wall_time; }

void CM_ModelBounds(clipHandle_t model, vec_t *mins, vec_t *maxs)
{
    assert(model == 0);
    for (int i = 0; i < 3; ++i) {
        mins[i] = -100.0f;
        maxs[i] = world_max;
    }
}

void AngleVectors(const vec_t *angles, vec_t *forward, vec_t *right, vec_t *up)
{
    (void)angles;
    memcpy(forward, (vec3_t){1, 0, 0}, sizeof(vec3_t));
    memcpy(right, (vec3_t){0, -1, 0}, sizeof(vec3_t));
    memcpy(up, (vec3_t){0, 0, 1}, sizeof(vec3_t));
}

void CG_CalcEntityLerpPositions(centity_t *cent)
{
    memcpy(cent->lerpOrigin, cent->nextState.pos.trBase, sizeof(vec3_t));
}

void CG_OffsetThirdPersonView(float height, int clientNum, int chase)
{
    assert(chase && clientNum == 7 && height == 60.0f);
    cgArray[0].refdef.vieworg[0] -= 40.0f;
}

static void refuse_all(void)
{
    const char *modes[] = { "player", "free", "follow" };
    for (unsigned int i = 0; i < sizeof(modes) / sizeof(*modes); ++i) {
        args[0] = "demo_camera";
        args[1] = modes[i];
        camera();
    }
    args[0] = "demo_follow";
    args[1] = "7";
    follow();
    assert(CL_DemoCameraMode() == DEMO_CAMERA_RECORDED);
    assert(cl_demoControl.cameraMode == DEMO_CAMERA_RECORDED);
    assert(!cl_demoControl.active);
    assert(!CL_DemoCameraKey(119, 1, "+forward"));
    assert(!CL_DemoCameraMouse(10, -5));
}

static void select_camera(const char *mode)
{
    args[0] = "demo_camera";
    args[1] = mode;
    camera();
}

static void update_camera(void)
{
    wall_time += 50;
    CG_DemoCameraUpdate();
}

static void check_detached_camera(void)
{
    cg_t *cg = &cgArray[0];
    cgs_t *cgs = (cgs_t *)cgsArray;
    cg->demoType = DEMO_TYPE_CLIENT;
    cg->nextSnap = &snapshot;
    strcpy(cgs->mapname, "map_a");

    /* Camera movement uses wall time with the recording clock held. */
    select_camera("free");
    update_camera();
    assert(CG_DemoCameraDetached());
    cl_demoControl.paused = 1;
    const unsigned int speeds[] = {2, 5, 10, 20, 40, 80};
    for (unsigned int i = 0; i < sizeof(speeds) / sizeof(*speeds); ++i) {
        select_camera("player");
        cg->refdef.vieworg[0] = 0.0f;
        cl_demoControl.speed = speeds[i];
        select_camera("free");
        update_camera();
        assert(CL_DemoCameraKey('z', 1, "+forward"));
        update_camera();
        assert(fabsf(cg->refdef.vieworg[0] - 20.0f) < 0.001f);
        assert(CL_DemoCameraKey('z', 0, NULL));
    }

    assert(CL_DemoCameraKey('z', 1, "+forward"));
    assert(CL_DemoCameraKey('r', 1, "+sprint"));
    update_camera();
    assert(fabsf(cg->refdef.vieworg[0] - 68.0f) < 0.001f);
    update_camera();
    assert(cg->refdef.vieworg[0] == 100.0f);
    CL_DemoCameraSetPointer(1);
    assert(!CL_DemoCameraKey('z', 1, "+forward"));
    assert(!CL_DemoCameraMouse(10, -5));
    CL_DemoCameraSetPointer(0);

    strcpy(cgs->mapname, "map_b");
    update_camera();
    assert(CL_DemoCameraMode() == DEMO_CAMERA_FREE);
    strcpy(cgs->mapname, "map_c");
    world_max = 50.0f;
    update_camera();
    assert(CL_DemoCameraMode() == DEMO_CAMERA_RECORDED);

    args[0] = "demo_follow";
    args[1] = "7";
    follow();
    snapshot.numClients = 1;
    snapshot.clients[0] = (clientState_t){.clientIndex = 7, .team = TEAM_AXIS, .name = "Pike"};
    snapshot.numEntities = 1;
    snapshot.entities[0] = (entityState_t){.number = 7, .eType = 1};
    entities[7].nextState.pos.trBase[0] = 50;
    update_camera();
    assert(!CG_DemoCameraFollowMissing());
    assert(!strcmp(CG_DemoCameraFollowName(), "Pike"));
    assert(cg->refdef.vieworg[0] == 10.0f);
    snapshot.numEntities = 0;
    update_camera();
    assert(CG_DemoCameraFollowMissing() && cg->refdef.vieworg[0] == 10.0f);
    snapshot.numEntities = 1;
    entities[7].nextState.pos.trBase[0] = 80;
    update_camera();
    assert(!CG_DemoCameraFollowMissing() && cg->refdef.vieworg[0] == 40.0f);
}

int main(void)
{
    CL_DemoControlRegisterCommands();
    assert(camera && follow);
    refuse_all();
    clientConnections[0].state = CA_ACTIVE;
    refuse_all();
    clientConnections[0].demorecording = 1;
    clientConnections[0].demofile = 1;
    refuse_all();
    clientConnections[0].demorecording = 0;
    clientConnections[0].demofile = 0;
    clientConnections[0].demoplaying = 1;
    refuse_all(); /* Boolean alone cannot authorize camera rendering or input. */
    clientConnections[0].demofile = 1;
    clientConnections[0].isTimeDemo = 1;
    refuse_all();
    clientConnections[0].isTimeDemo = 0;
    server_running.current.enabled = 1;
    refuse_all();
    assert(diagnostics == 24);
    server_running.current.enabled = 0;
    args[0] = "demo_camera";
    args[1] = "free";
    camera();
    assert(CL_DemoCameraMode() == DEMO_CAMERA_FREE);
    assert(CL_DemoCameraKey(119, 1, "+forward"));
    assert(CL_DemoCameraMouse(10, -5));
    check_detached_camera();
    clientConnections[0].demoplaying = 0;
    assert(!CG_DemoCameraDetached());
    assert(CL_DemoCameraMode() == DEMO_CAMERA_RECORDED);
    assert(!CL_DemoCameraKey(119, 1, "+forward"));
    assert(!CL_DemoCameraMouse(10, -5));
    CL_DemoControlReset();
    assert(cl_demoControl.cameraMode == DEMO_CAMERA_RECORDED);
    assert(!cl_demoControl.active);
    puts("PASS recording camera authorization and reset");
}
