#include "common_types.h"
#include "headers/PC/cgame_mp/cg_local.h"
#include "cg_demo_camera.h"
#include "cg_demo_bar_layout.h"

#include <math.h>
#include <string.h>

extern clientConnection_t clientConnections[1];
extern clientActive_t clients[1];
extern const dvar_t *com_sv_running;
extern qkey_t *keys;
extern const dvar_t *cl_sensitivity, *m_pitch, *m_yaw;
extern int Cmd_Argc(void);
extern char *Cmd_Argv(int arg);
extern void Cmd_AddCommand(const char *name, void (*command)(void));
extern void Cmd_RemoveCommand(const char *name);
extern void Com_Printf(const char *fmt, ...);
extern int I_stricmp(const char *a, const char *b);
extern int I_strnicmp(const char *a, const char *b, size_t n);
extern int Sys_Milliseconds(void);
extern void CM_ModelBounds(clipHandle_t model, vec_t *mins, vec_t *maxs);
extern float LerpAngle(float from, float to, float frac);
extern void AngleVectors(const vec_t *angles, vec_t *forward, vec_t *right, vec_t *up);
extern void AnglesToAxis(const vec_t *angles, vec3_t *axis);
extern void CG_CalcEntityLerpPositions(centity_t *cent);
extern void CG_ProcessEntity(centity_t *cent);
extern void CG_UpdatePlayerDObj(centity_t *cent);
extern struct DObj_s *Com_GetClientDObj(int handle, int localClientNum);
extern void CG_DObjUpdateInfo(struct DObj_s *obj);
extern void BG_PlayerStateToEntityState(playerState_t *ps, entityState_t *es, qboolean snap, int handler);

enum {
    CAM_FORWARD = 1 << 0, CAM_BACK = 1 << 1,
    CAM_LEFT = 1 << 2, CAM_RIGHT = 1 << 3,
    CAM_UP = 1 << 4, CAM_DOWN = 1 << 5,
    CAM_FAST = 1 << 6, CAM_SLOW = 1 << 7,
    CAM_CLIENTS = 64,
    CAM_INSIDE = 40, /* units from a player's eyes: their helmet would fill the picture */
    CAM_ICON = 64, /* units from the icon over a player: nearer it covers much of the picture */
    CAM_LINE_AFTER = 1000, /* most players are there within the first pictures of a map */
    CAM_LINE_UNTIL = 7000
};

static struct {
    vec3_t origin;
    vec3_t angles;
    char map[sizeof(cgs->mapname)];
    char followName[sizeof(((clientState_t *)0)->name) + 1];
    unsigned int lastTime;
    int hasPose;
    int followMissing;
    int away;               /* A map began without the followed player: the recording player's view until they are seen. */
    demoCameraLine_t line;  /* Said for a while from lineFrom on. */
    int lineFrom;
    int pointer;
    unsigned char keys[256];
    float mouseX, mouseY;
} camera;
static centity_t demoPlayerEntity;

static int CL_DemoCameraAllowed(void)
{
    const clientConnection_t *conn = &clientConnections[0];
    /* Both the local file and playback flag belong to the client lifecycle.
       Neither a dvar nor a remote snapshot can set them. */
    return conn->demoplaying && conn->demofile && !conn->isTimeDemo &&
           com_sv_running && !com_sv_running->current.enabled;
}

demoCameraMode_t CL_DemoCameraMode(void)
{
    if (cl_demoControl.cameraMode != DEMO_CAMERA_RECORDED && CL_DemoCameraAllowed())
        return cl_demoControl.cameraMode;
    return DEMO_CAMERA_RECORDED;
}

static int CL_DemoCameraCommandAllowed(void)
{
    if (CL_DemoCameraAllowed())
        return 1;
    Com_Printf("%s only works during local recording playback outside timedemo.\n", Cmd_Argv(0));
    return 0;
}

static const clientState_t *CG_DemoCameraClient(int clientNum)
{
    const snapshot_t *snap = cg->nextSnap;
    if (clientConnections[0].state != CA_ACTIVE || !snap ||
        (unsigned int)clientNum >= CAM_CLIENTS || clientNum == clientConnections[0].clientNum)
        return NULL;

    for (int i = 0; i < snap->numClients; ++i) {
        const clientState_t *client = &snap->clients[i];
        if (client->clientIndex == clientNum && client->team != TEAM_SPECTATOR)
            return client;
    }
    return NULL;
}

static int CG_DemoCameraCycle(int clientNum, int direction)
{
    if (clientNum < 0)
        clientNum = direction > 0 ? CAM_CLIENTS - 1 : 0;
    for (int i = 0; i < CAM_CLIENTS; ++i) {
        clientNum = (clientNum + direction + CAM_CLIENTS) % CAM_CLIENTS;
        if (CG_DemoCameraClient(clientNum))
            return clientNum;
    }
    return -1;
}

static void CG_DemoCameraClearInput(void)
{
    memset(camera.keys, 0, sizeof(camera.keys));
    camera.mouseX = camera.mouseY = 0.0f;
}

static void CL_DemoCameraSelect(demoCameraMode_t mode, int clientNum)
{
    CL_DemoControlStart();
    if (cl_demoControl.cameraMode != mode) {
        camera.hasPose = 0;
        camera.followName[0] = '\0';
        camera.followMissing = 0;
        camera.pointer = 0;
        CG_DemoCameraClearInput();
    } else if (cl_demoControl.followClientNum != clientNum) {
        camera.followName[0] = '\0';
        camera.followMissing = 0;
    }
    camera.away = 0;
    camera.line = DEMO_CAMERA_LINE_NONE;
    cl_demoControl.cameraMode = mode;
    cl_demoControl.followClientNum = clientNum;
}

static void CL_DemoCamera_f(void)
{
    if (!CL_DemoCameraCommandAllowed())
        return;
    if (Cmd_Argc() == 2) {
        const char *arg = Cmd_Argv(1);
        if (!I_stricmp(arg, "player")) {
            CL_DemoCameraSelect(DEMO_CAMERA_RECORDED, -1);
            return;
        }
        if (!I_stricmp(arg, "follow")) {
            int clientNum = cl_demoControl.cameraMode == DEMO_CAMERA_FOLLOW ?
                            cl_demoControl.followClientNum : CG_DemoCameraCycle(-1, 1);
            CL_DemoCameraSelect(DEMO_CAMERA_FOLLOW, clientNum);
            return;
        }
        if (!I_stricmp(arg, "free")) {
            CL_DemoCameraSelect(DEMO_CAMERA_FREE, -1);
            return;
        }
    }
    Com_Printf("Usage: demo_camera <player|follow|free>\n");
}

static void CL_DemoFollow_f(void)
{
    if (!CL_DemoCameraCommandAllowed())
        return;
    if (Cmd_Argc() == 2) {
        const char *arg = Cmd_Argv(1);
        int target = cl_demoControl.cameraMode == DEMO_CAMERA_FOLLOW ?
                     cl_demoControl.followClientNum : -1;
        if (!I_stricmp(arg, "next") || !I_stricmp(arg, "previous")) {
            int next = CG_DemoCameraCycle(target, !I_stricmp(arg, "next") ? 1 : -1);
            CL_DemoCameraSelect(DEMO_CAMERA_FOLLOW, next < 0 ? target : next);
            return;
        }
        if (arg[0] >= '0' && arg[0] <= '9') {
            int number = arg[0] - '0';
            arg++;
            if (arg[0] >= '0' && arg[0] <= '9') {
                number = number * 10 + arg[0] - '0';
                arg++;
            }
            if (!*arg && number < CAM_CLIENTS && number != clientConnections[0].clientNum) {
                CL_DemoCameraSelect(DEMO_CAMERA_FOLLOW, number);
                return;
            }
        }
    }
    Com_Printf("Usage: demo_follow <next|previous|other client number 0-63>\n");
}

void CL_DemoCameraRegisterCommands(void)
{
    Cmd_AddCommand("demo_camera", CL_DemoCamera_f);
    Cmd_AddCommand("demo_follow", CL_DemoFollow_f);
}

void CL_DemoCameraRemoveCommands(void)
{
    Cmd_RemoveCommand("demo_camera");
    Cmd_RemoveCommand("demo_follow");
}

static int CL_DemoCameraCapturesInput(void)
{
    return CL_DemoCameraMode() == DEMO_CAMERA_FREE &&
           !camera.pointer && !clients[0].keyCatchers && !cl_demoControl.seeking;
}

void CL_DemoCameraSetPointer(int visible)
{
    int pointer = visible && CL_DemoCameraMode() == DEMO_CAMERA_FREE;
    if (camera.pointer != pointer) {
        camera.pointer = pointer;
        camera.mouseX = camera.mouseY = 0.0f;
    }
}

static const char *CL_DemoCameraBindingWord(const char *word, const char *end)
{
    while (word < end) {
        if ((signed char)*word <= ' ') {
            ++word;
        } else if (*word == '/' && word[1] == '*') {
            word += 2;
            while (end - word >= 2 && !(word[0] == '*' && word[1] == '/'))
                ++word;
            if (end - word < 2)
                return end;
            word += 2;
        } else {
            break;
        }
    }
    return word;
}

static unsigned char CL_DemoCameraBindingAction(const char *binding)
{
    static const struct {
        const char *command;
        unsigned char action;
    } actions[] = {
        { "+forward", CAM_FORWARD }, { "+back", CAM_BACK },
        { "+moveleft", CAM_LEFT }, { "+moveright", CAM_RIGHT },
        { "+leanright", CAM_UP }, { "+gostand", CAM_UP }, { "+moveup", CAM_UP },
        { "+leanleft", CAM_DOWN }, { "+stance", CAM_DOWN }, { "+movedown", CAM_DOWN },
        { "goprone", CAM_DOWN }, { "toggleprone", CAM_DOWN }, { "+prone", CAM_DOWN },
        { "gocrouch", CAM_DOWN }, { "togglecrouch", CAM_DOWN },
        { "+melee_breath", CAM_FAST }, { "+holdbreath", CAM_FAST },
        { "+breath_binoculars", CAM_FAST }, { "+speed", CAM_SLOW },
    };

    while (*binding) {
        const char *end = binding;
        int quoted = 0;
        /* Match Cbuf_ExecuteInternal's command separators. */
        while (*end && *end != '\r' && *end != '\n' && (*end != ';' || quoted)) {
            if (*end++ == '"')
                quoted = !quoted;
        }
        const char *word = CL_DemoCameraBindingWord(binding, end);
        binding = *end ? end + 1 : end;
        quoted = word < end && *word == '"';
        word += quoted;

        /* Inspect the command name without changing the engine's active argv. */
        for (unsigned int i = 0; i < sizeof(actions) / sizeof(actions[0]); ++i) {
            size_t length = strlen(actions[i].command);
            if (length > (size_t)(end - word) || I_strnicmp(word, actions[i].command, length))
                continue;
            const char *rest = word + length;
            if (rest == end || *rest == '"' || (!quoted &&
                ((signed char)*rest <= ' ' || (*rest == '/' && (rest[1] == '/' || rest[1] == '*')))))
                return actions[i].action;
        }
    }
    return 0;
}

int CL_DemoCameraKey(int key, int down, const char *binding)
{
    if (CL_DemoCameraMode() != DEMO_CAMERA_FREE || (unsigned int)key >= sizeof(camera.keys))
        return 0;
    if (!down) {
        int handled = camera.keys[key] != 0;
        camera.keys[key] = 0;
        return handled;
    }
    if (!binding || !CL_DemoCameraCapturesInput())
        return 0;

    unsigned char action = CL_DemoCameraBindingAction(binding);
    if (!action)
        return 0;
    camera.keys[key] = action;
    return 1;
}

/* The player's own keys for up, down and faster, -1 where there is none. Keys the bar takes first do not count. */
void CG_DemoCameraKeys(int *up, int *down, int *fast)
{
    *up = *down = *fast = -1;
    for (int key = 0; key < 256; ++key) {
        const char *binding = keys[key].binding;
        const unsigned char action = binding && DemoBar_KeyControl(key, 0, 1) == BAR_NONE ? CL_DemoCameraBindingAction(binding) : 0;
        int *which = action == CAM_UP ? up : action == CAM_DOWN ? down : action == CAM_FAST ? fast : NULL;
        if (which && *which < 0)
            *which = key;
    }
}

int CL_DemoCameraMouse(int dx, int dy)
{
    if (!CL_DemoCameraCapturesInput())
        return 0;
    camera.mouseX += (float)dx;
    camera.mouseY += (float)dy;
    return 1;
}

int CG_DemoCameraFollowMissing(void)
{
    return CL_DemoCameraMode() == DEMO_CAMERA_FOLLOW && camera.followMissing && !camera.away;
}

int CG_DemoCameraAway(void)
{
    return CL_DemoCameraMode() == DEMO_CAMERA_FOLLOW && camera.away;
}

demoCameraLine_t CG_DemoCameraLine(void)
{
    const int since = Sys_Milliseconds() - camera.lineFrom;

    if (!CL_DemoCameraAllowed() || since < 0 || since >= CAM_LINE_UNTIL ||
        (camera.line == DEMO_CAMERA_LINE_AWAY && since < CAM_LINE_AFTER))
        return DEMO_CAMERA_LINE_NONE;
    return camera.line;
}

const char *CG_DemoCameraFollowName(void)
{
    return CL_DemoCameraMode() == DEMO_CAMERA_FOLLOW ? camera.followName : "";
}

static int CG_DemoCameraChosen(void)
{
    return !cg->cubemapShot && cg->demoType == DEMO_TYPE_CLIENT &&
           CL_DemoCameraMode() != DEMO_CAMERA_RECORDED;
}

int CG_DemoCameraDetached(void)
{
    return CG_DemoCameraChosen() && !camera.away;
}

static void CG_DemoCameraFree(unsigned int elapsed, const vec3_t mins, const vec3_t maxs)
{
    int capturesInput = CL_DemoCameraCapturesInput();
    if (!capturesInput)
        camera.mouseX = camera.mouseY = 0.0f;

    camera.angles[0] = fminf(89.0f, fmaxf(-89.0f, camera.angles[0] +
                         m_pitch->current.value * cl_sensitivity->current.value * camera.mouseY));
    camera.angles[1] = remainderf(camera.angles[1] -
                       m_yaw->current.value * cl_sensitivity->current.value * camera.mouseX, 360.0f);
    camera.angles[2] = 0.0f;
    camera.mouseX = camera.mouseY = 0.0f;

    unsigned int actions = 0;
    /* A pointer handoff suspends movement. Releases still clear captured keys. */
    if (capturesInput) {
        for (unsigned int i = 0; i < sizeof(camera.keys); ++i)
            actions |= camera.keys[i];
    }

    float forwardMove = !!(actions & CAM_FORWARD) - !!(actions & CAM_BACK);
    float rightMove = !!(actions & CAM_RIGHT) - !!(actions & CAM_LEFT);
    float upMove = !!(actions & CAM_UP) - !!(actions & CAM_DOWN);
    float speed = actions & CAM_SLOW ? 160.0f : (actions & CAM_FAST ? 960.0f : 400.0f);
    vec3_t forward, right;
    AngleVectors(camera.angles, forward, right, NULL);
    float length = sqrtf(forwardMove * forwardMove + rightMove * rightMove + upMove * upMove);
    float distance = speed * (float)elapsed * 0.001f / fmaxf(1.0f, length);
    for (int i = 0; i < 3; ++i) {
        float offset = forwardMove * forward[i] + rightMove * right[i];
        if (i == 2)
            offset += upMove;
        camera.origin[i] = fminf(maxs[i], fmaxf(mins[i], camera.origin[i] + distance * offset));
    }
}

static float CG_DemoCameraEyes(int eFlags)
{
    return eFlags & 4 ? 11.0f : eFlags & 8 ? 40.0f : 60.0f;
}

int CG_DemoCameraInside(const float origin[3], int eFlags)
{
    const float x = camera.origin[0] - origin[0], y = camera.origin[1] - origin[1];
    const float z = camera.origin[2] - origin[2] - CG_DemoCameraEyes(eFlags);
    return CG_DemoCameraDetached() && camera.hasPose && x * x + y * y + z * z < (float)(CAM_INSIDE * CAM_INSIDE);
}

int CG_DemoCameraAtIcon(const float origin[3])
{
    const float x = camera.origin[0] - origin[0], y = camera.origin[1] - origin[1], z = camera.origin[2] - origin[2];
    return CG_DemoCameraDetached() && camera.hasPose && x * x + y * y + z * z < (float)(CAM_ICON * CAM_ICON);
}

static void CG_DemoCameraChase(const vec3_t origin, const vec3_t angles, float height, int clientNum)
{
    memcpy(cg->refdef.vieworg, origin, sizeof(vec3_t));
    memcpy(cg->refdefViewAngles, angles, sizeof(vec3_t));
    cg->refdefViewAngles[0] = remainderf(cg->refdefViewAngles[0], 360.0f);
    cg->refdefViewAngles[2] = 0.0f;
    CG_OffsetThirdPersonView(height, clientNum, 1);
    memcpy(camera.origin, cg->refdef.vieworg, sizeof(vec3_t));
    memcpy(camera.angles, cg->refdefViewAngles, sizeof(vec3_t));
    camera.followMissing = 0;
    if (camera.away) {
        camera.away = 0;
        camera.line = DEMO_CAMERA_LINE_NONE;
    }
}

static void CG_DemoCameraFollow(void)
{
    int clientNum = cl_demoControl.followClientNum;
    if (clientNum < 0) {
        clientNum = CG_DemoCameraCycle(-1, 1);
        cl_demoControl.followClientNum = clientNum;
    }

    const clientState_t *client = CG_DemoCameraClient(clientNum);
    if (client) {
        memcpy(camera.followName, client->name, sizeof(client->name));
        camera.followName[sizeof(client->name)] = '\0';
    }

    camera.followMissing = 1;
    const snapshot_t *snap = cg->nextSnap;
    for (int i = 0; client && i < snap->numEntities; ++i) {
        const entityState_t *es = &snap->entities[i];
        if (es->eType != 1 || es->number != clientNum || (es->eFlags & (0x20 | 0x20000)))
            continue;

        centity_t *cent = &cg_entities[clientNum];
        CG_CalcEntityLerpPositions(cent);
        CG_DemoCameraChase(cent->lerpOrigin, cg->bgs.clientinfo[clientNum].playerAngles, CG_DemoCameraEyes(es->eFlags), clientNum);
        return;
    }

    /* A killcam or spectator view can carry this client as player state
       instead of a packet entity. */
    const playerState_t *ps = &snap->ps;
    if (client && ps->clientNum == clientNum && ps->pm_type < 4) {
        vec3_t origin, angles;
        memcpy(origin, cg->refdef.vieworg, sizeof(origin));
        origin[2] -= ps->viewHeightCurrent;
        const playerState_t *prev = &cg->snap->ps;
        for (int i = 0; i < 3; ++i)
            angles[i] = LerpAngle(prev->viewangles[i], ps->viewangles[i], cg->frameInterpolation);
        CG_DemoCameraChase(origin, angles, ps->viewHeightCurrent, clientNum);
    }
}

void CG_DemoCameraUpdate(void)
{
    if (!CG_DemoCameraChosen())
        return;

    unsigned int now = (unsigned int)Sys_Milliseconds();
    unsigned int elapsed = camera.hasPose ? now - camera.lastTime : 0;
    camera.lastTime = now;
    if (elapsed > 100)
        elapsed = 100;

    int newMap = strcmp(camera.map, cgs->mapname) != 0;
    if (newMap) {
        memcpy(camera.map, cgs->mapname, sizeof(camera.map));
        if (CL_DemoCameraMode() == DEMO_CAMERA_FOLLOW && camera.hasPose) {
            camera.hasPose = 0;
            camera.away = 1;
            camera.line = DEMO_CAMERA_LINE_AWAY;
            camera.lineFrom = (int)now;
        }
    }

    if (CL_DemoCameraMode() == DEMO_CAMERA_FREE) {
        vec3_t mins, maxs;
        CM_ModelBounds(0, mins, maxs);
        if (newMap && camera.hasPose) {
            for (int i = 0; i < 3; ++i) {
                if (camera.origin[i] < mins[i] || camera.origin[i] > maxs[i]) {
                    CL_DemoCameraSelect(DEMO_CAMERA_RECORDED, -1);
                    camera.line = DEMO_CAMERA_LINE_OUTSIDE;
                    camera.lineFrom = (int)now;
                    return;
                }
            }
        }
        if (!camera.hasPose) {
            memcpy(camera.origin, cg->refdef.vieworg, sizeof(vec3_t));
            memcpy(camera.angles, cg->nextSnap->ps.viewangles, sizeof(vec3_t));
            camera.angles[0] = remainderf(camera.angles[0], 360.0f);
        }
        CG_DemoCameraFree(elapsed, mins, maxs);
    } else {
        if (!camera.hasPose) {
            memcpy(camera.origin, cg->refdef.vieworg, sizeof(vec3_t));
            memcpy(camera.angles, cg->nextSnap->ps.viewangles, sizeof(vec3_t));
        }
        CG_DemoCameraFollow();
        if (camera.away)
            return;
    }
    camera.hasPose = 1;
    memcpy(cg->refdef.vieworg, camera.origin, sizeof(vec3_t));
}

void CG_DemoCameraApply(void)
{
    memcpy(cg->refdef.vieworg, camera.origin, sizeof(vec3_t));
    memcpy(cg->refdefViewAngles, camera.angles, sizeof(vec3_t));
    AnglesToAxis(camera.angles, cg->refdef.viewaxis);
}

void CG_DemoCameraDrawPlayer(void)
{
    playerState_t ps = cg->predictedPlayerState;
    if (ps.pm_type >= 4 || (unsigned int)ps.clientNum >= CAM_CLIENTS)
        return;
    for (int i = 0; i < cg->nextSnap->numEntities; ++i) {
        if (cg->nextSnap->entities[i].number == ps.clientNum)
            return;
    }

    /* Ordinary snapshots carry the recorder only as player state.
       Build a body for rendering from a copy, without replaying its events. */
    centity_t *cent = &demoPlayerEntity;
    memset(cent, 0, sizeof(*cent));
    ps.oldEventSequence = ps.eventSequence;
    ps.entityEventSequence = ps.eventSequence;
    cent->nextState.number = ps.clientNum;
    BG_PlayerStateToEntityState(&ps, &cent->nextState, 0, 0);
    cent->nextState.eType = 1;
    cent->nextState.groundEntityNum = 0x3ff;
    cent->currentState = cent->nextState;
    cent->nextValid = 1;
    CG_UpdatePlayerDObj(cent);
    struct DObj_s *obj = Com_GetClientDObj(ps.clientNum, 0);
    if (obj)
        CG_DObjUpdateInfo(obj);
    CG_CalcEntityLerpPositions(cent);
    CG_ProcessEntity(cent);
}
