#include "common_types.h"
#include "PC/cgame_mp/cg_demo_camera.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>

#include "demo_camera_source.h"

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
static int input_failures;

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
int I_strnicmp(const char *a, const char *b, size_t n) { return strncasecmp(a, b, n); }

int Sys_Milliseconds(void) { return wall_time; }

void CM_ModelBounds(clipHandle_t model, vec_t *mins, vec_t *maxs)
{
    assert(model == 0);
    for (int i = 0; i < 3; ++i) {
        mins[i] = -100.0f;
        maxs[i] = world_max;
    }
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

/* The bar and the jumps have tests of their own. */
void CL_DemoBarReset(void) {}
void CL_DemoSeekReset(void) {}
void CL_DemoSeekRegisterCommands(void) {}
void CL_DemoSeekRemoveCommands(void) {}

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

static void check_input(int ok, const char *binding, const char *expectation)
{
    if (!ok) {
        fprintf(stderr, "FAIL camera input [%s]: %s\n", binding, expectation);
        ++input_failures;
    }
}

static void check_position(const vec3_t expected, const char *binding, const char *expectation)
{
    const float *position = cgArray[0].refdef.vieworg;
    check_input(fabsf(position[0] - expected[0]) < 0.001f &&
                fabsf(position[1] - expected[1]) < 0.001f &&
                fabsf(position[2] - expected[2]) < 0.001f, binding, expectation);
}

static void reset_free_camera(float pitch)
{
    select_camera("player");
    memset(cgArray[0].refdef.vieworg, 0, sizeof(vec3_t));
    snapshot.ps.viewangles[0] = pitch;
    select_camera("free");
    update_camera();
}

static void check_free_camera_input(void)
{
    static const struct {
        int key;
        const char *binding;
        vec3_t move;
        int forward;
    } cases[] = {
        /* Movement binds from default_mp.cfg. */
        { 'w', "+forward", {20, 0, 0}, 0 },
        { 's', "+back", {-20, 0, 0}, 0 },
        { 'a', "+moveleft", {0, 20, 0}, 0 },
        { 'd', "+moveright", {0, -20, 0}, 0 },
        { 'q', "+leanleft", {0, 0, -20}, 0 },
        { 'e', "+leanright", {0, 0, 20}, 0 },
        { 0xa0, "+melee_breath", {48, 0, 0}, 1 }, /* SHIFT */
        { ' ', "+gostand", {0, 0, 20}, 0 },
        { 0x9f, "goprone", {0, 0, -20}, 0 }, /* CTRL */
        { 'c', "gocrouch", {0, 0, -20}, 0 },
        { 'r', "+moveup", {0, 0, 20}, 0 },
        { 'r', "+stance", {0, 0, -20}, 0 },
        { 'r', "+movedown", {0, 0, -20}, 0 },
        { 'r', "toggleprone", {0, 0, -20}, 0 },
        { 'r', "+prone", {0, 0, -20}, 0 },
        { 'r', "togglecrouch", {0, 0, -20}, 0 },
        { 'r', "+holdbreath", {48, 0, 0}, 1 },
        { 'r', "+breath_binoculars", {48, 0, 0}, 1 },
        { 'r', "+speed", {8, 0, 0}, 1 },
        { 'r', "+forward; set x 1", {20, 0, 0}, 0 },
        { 'r', "set x \"a;+back;b\"; \t+FoRwArD; +back", {20, 0, 0}, 0 },
        { 'r', "set x 1\r\n +back", {-20, 0, 0}, 0 },
        { 'r', "/* comment */ \"+forward\" extra", {20, 0, 0}, 0 },
    };
    for (unsigned int i = 0; i < sizeof(cases) / sizeof(*cases); ++i) {
        int key = cases[i].key;
        const char *binding = cases[i].binding;
        reset_free_camera(0);
        if (cases[i].forward)
            assert(CL_DemoCameraKey('w', 1, "+forward"));
        check_input(CL_DemoCameraKey(key, 1, binding), binding, "consume the press");
        update_camera();
        check_position(cases[i].move, binding, "move while held");
        update_camera();
        const vec3_t twice = {2 * cases[i].move[0], 2 * cases[i].move[1], 2 * cases[i].move[2]};
        check_position(twice, binding, "keep moving without another press");
        check_input(CL_DemoCameraKey(key, 0, NULL), binding, "consume the release");
        if (cases[i].forward)
            assert(CL_DemoCameraKey('w', 0, NULL));
        update_camera();
        check_position(twice, binding, "stop after release");
    }
    check_input(!CL_DemoCameraKey('r', 1, "+sprint"), "+sprint", "ignore nonexistent command");
    check_input(!CL_DemoCameraKey('r', 1, "set x \"1;+forward;2\""), "quoted semicolon",
                "ignore commands inside an argument");
    check_input(!CL_DemoCameraKey('r', 1, "+forward_extra"), "+forward_extra", "require a whole command name");

    reset_free_camera(90);
    assert(CL_DemoCameraKey('r', 1, "+moveup"));
    update_camera();
    check_position((vec3_t){0, 0, 20}, "+moveup", "move on world Z while looking down");
    assert(CL_DemoCameraKey('r', 0, NULL));
    reset_free_camera(90);
    assert(CL_DemoCameraKey('r', 1, "+movedown"));
    update_camera();
    check_position((vec3_t){0, 0, -20}, "+movedown", "move on world Z while looking down");

    reset_free_camera(0);
    assert(CL_DemoCameraKey('w', 1, "+forward"));
    update_camera();
    CL_DemoCameraSetPointer(1);
    update_camera();
    check_position((vec3_t){20, 0, 0}, "+forward", "stop moving while the pointer is visible");
    assert(!CL_DemoCameraMouse(10, -5));
    assert(!CL_DemoCameraKey('s', 1, "+back"));
    CL_DemoCameraSetPointer(0);
    update_camera();
    check_position((vec3_t){40, 0, 0}, "+forward", "resume the held key when the pointer leaves");
    CL_DemoCameraSetPointer(1);
    check_input(CL_DemoCameraKey('w', 0, NULL), "+forward", "consume release while the pointer is visible");
    CL_DemoCameraSetPointer(0);
    update_camera();
    check_position((vec3_t){40, 0, 0}, "+forward", "stay stopped after releasing with the pointer visible");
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

    /* A player whose eyes are within 40 units of the camera is not drawn: standing, crouched, prone. */
    static const struct { int eFlags; float eyes; } stances[] = { { 0, 60.0f }, { 8, 40.0f }, { 4, 11.0f } };
    for (int i = 0; i < 3; ++i) {
        const float *at = cg->refdef.vieworg;
        vec3_t feet = { at[0], at[1], at[2] - stances[i].eyes };
        assert(CG_DemoCameraInside(feet, stances[i].eFlags));
        feet[0] += 39.0f;
        assert(CG_DemoCameraInside(feet, stances[i].eFlags));
        feet[0] += 2.0f;
        assert(!CG_DemoCameraInside(feet, stances[i].eFlags));
    }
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
    for (int i = 0; i < 5; ++i)
        update_camera();
    assert(cg->refdef.vieworg[0] == 100.0f);
    assert(CL_DemoCameraKey('z', 0, NULL));

    strcpy(cgs->mapname, "map_b");
    update_camera();
    assert(CL_DemoCameraMode() == DEMO_CAMERA_FREE);
    strcpy(cgs->mapname, "map_c");
    world_max = 50.0f;
    assert(CG_DemoCameraLine() == DEMO_CAMERA_LINE_NONE);
    update_camera();
    assert(CL_DemoCameraMode() == DEMO_CAMERA_RECORDED);
    assert(CG_DemoCameraLine() == DEMO_CAMERA_LINE_OUTSIDE);
    wall_time += 7000;
    assert(CG_DemoCameraLine() == DEMO_CAMERA_LINE_NONE);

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

    /* The next map begins without the followed player: the recording player's view, and a line for a while. */
    strcpy(cgs->mapname, "map_d");
    snapshot.numClients = snapshot.numEntities = 0;
    for (int i = 0; i < 160; ++i) {
        cg->refdef.vieworg[0] = 5.0f + (float)i;
        update_camera();
        assert(CL_DemoCameraMode() == DEMO_CAMERA_FOLLOW && CG_DemoCameraAway());
        assert(!CG_DemoCameraDetached() && !CG_DemoCameraFollowMissing());
        assert(cg->refdef.vieworg[0] == 5.0f + (float)i);
        assert(!strcmp(CG_DemoCameraFollowName(), "Pike"));
        assert(CG_DemoCameraLine() == (i * 50 >= 1000 && i * 50 < 7000 ? DEMO_CAMERA_LINE_AWAY : DEMO_CAMERA_LINE_NONE));
    }
    /* Listed, but not yet seen. */
    snapshot.numClients = 1;
    update_camera();
    assert(CG_DemoCameraAway());
    snapshot.numEntities = 1;
    update_camera();
    assert(!CG_DemoCameraAway() && CG_DemoCameraDetached() && cg->refdef.vieworg[0] == 40.0f);
    /* Gone again on the same map: the camera stays, as before. */
    snapshot.numEntities = 0;
    update_camera();
    assert(CG_DemoCameraFollowMissing() && CG_DemoCameraDetached() && cg->refdef.vieworg[0] == 40.0f);
    /* And another map, where they are from the start: no line. */
    strcpy(cgs->mapname, "map_e");
    snapshot.numEntities = 1;
    update_camera();
    wall_time += 2000;
    assert(!CG_DemoCameraAway() && CG_DemoCameraLine() == DEMO_CAMERA_LINE_NONE);

    /* An icon right at the camera is left out, in the follow and the free camera only. */
    vec3_t icon = { cg->refdef.vieworg[0] + 63.0f, cg->refdef.vieworg[1], cg->refdef.vieworg[2] };
    assert(CG_DemoCameraAtIcon(icon));
    icon[0] += 2.0f;
    assert(!CG_DemoCameraAtIcon(icon));
    select_camera("player");
    icon[0] -= 65.0f;
    assert(!CG_DemoCameraAtIcon(icon));

    world_max = 100.0f;
    check_free_camera_input();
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
    if (input_failures)
        return 1;
    puts("PASS recording camera authorization, reset and free camera input");
}
