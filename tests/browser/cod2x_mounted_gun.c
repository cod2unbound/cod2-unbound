/* sensitivity_MG turns a mounted gun in the browser build's CoD2x edition, whatever the player's
 * own sensitivity and zoom are.
 * Run with emcc -O2 -UNDEBUG -DWEB_BUILD=1 -DCOD2_CODX=1 -w -Isrc -Isrc/headers -Isrc/web/seams -I.
 * tests/browser/cod2x_mounted_gun.c -sERROR_ON_UNDEFINED_SYMBOLS=0 -o gun.js && node gun.js */
#include "PC/client_mp/cl_input.c"
#include <assert.h>
#include <stdio.h>

static clientActive_t client;
static clientActive_t *clientPointer = &client;
void *imp_cl = &clientPointer;
static LegacyHacks legacy;
LegacyHacks *legacyHacks = &legacy;
struct clientStatic_t cls;
unsigned int frame_msec = 10;
int com_frameTime = 10;
const dvar_t *cl_analog_attack_threshold, *cl_stanceHoldTime, *cl_nodelta;
static dvar_t speed, accel, showRate, freelook, filter, yaw, pitch, side, forward, bypass, mounted, other;
const dvar_t *cl_sensitivity = &speed, *cl_mouseAccel = &accel, *cl_showMouseRate = &showRate;
const dvar_t *cl_freelook = &freelook, *m_filter = &filter, *m_yaw = &yaw, *m_pitch = &pitch;
const dvar_t *m_side = &side, *m_forward = &forward, *cl_bypassMouseInput = &bypass;

void Cmd_AddCommand(const char *name, void (*run)(void)) { (void)name; (void)run; }
const dvar_t *Dvar_RegisterBool_mac(const char *name, int value, int flags) { return &other; }
const dvar_t *Dvar_RegisterInt(const char *name, int value, int min, int max, unsigned short flags) { return &other; }
const dvar_t *Dvar_RegisterFloat(const char *name, float value, float min, float max, unsigned short flags)
{
    if (strcmp(name, "sensitivity_MG"))
        return &other;
    assert(value == 1.0f && min == 0.01f && max == 100.0f && flags == 0x1001);
    mounted.current.value = value;
    return &mounted;
}
Bool PM_IsBinocularsADS(const playerState_t *ps) { (void)ps; return 0; }
const signed char ClampChar(const int i) { return i < -128 ? -128 : i > 127 ? 127 : i; }

static void turn(int flags, float setting, float wantYaw, float wantPitch)
{
    usercmd_t cmd = {0};
    memset(&client, 0, sizeof(client));
    client.snap.ps.eFlags = flags;
    client.cgameSensitivity = 0.25f;
    client.mouseDx[0] = 3;
    client.mouseDy[0] = 4;
    mounted.current.value = setting;
    CL_MouseMove(&cmd);
    float dyaw = client.viewangles[1] - wantYaw, dpitch = client.viewangles[0] - wantPitch;
    if (dyaw * dyaw + dpitch * dpitch > 1e-9f) {
        printf("yaw %f, pitch %f\n", client.viewangles[1], client.viewangles[0]);
        assert(!"turned by sensitivity_MG");
    }
}

int main(void)
{
    speed.current.value = 17;
    freelook.current.enabled = 1;
    yaw.current.value = pitch.current.value = 0.022f;
    side.current.value = forward.current.value = 0.25f;
    CL_InitInput();
    assert(mounted.current.value == 1.0f);

    turn(0x100, 1, -0.165f, 0.176f);   /* 3 x 2.5 and 4 x 2, as before the setting */
    turn(0x200, 2, -0.33f, 0.352f);
    turn(0x300, 0.5f, -0.0825f, 0.088f);
    turn(0, 2, -0.2805f, 0.374f);      /* on foot: 17 x 0.25 */

    printf("CoD2x mounted gun sensitivity: pass\n");
    return 0;
}
