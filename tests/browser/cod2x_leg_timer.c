/* A grenade thrower who changes stance does not keep the old leg animation on a match hosted in a page.
 * Run with emcc -O2 -UNDEBUG -DWEB_BUILD=1 -DCOD2_CODX=1 -w -Isrc -Isrc/headers -Isrc/PC/qcommon
 * -Isrc/web/seams -I. tests/browser/cod2x_leg_timer.c -sERROR_ON_UNDEFINED_SYMBOLS=0
 * -o legs.js && node legs.js */
#include "PC/bgame/bg_animation_mp.c"
#include <assert.h>
#include <stdio.h>

static bgs_t animations;
bgs_t *bgs = &animations;
static playerState_t player;
playerState_t *SV_GameClientNum(int n) { assert(n == 2); return &player; }
int Cod2x_GameVersion(void) { return 6; }
int Cod2x_PoseNeutral(void) { return 0; }
void Cod2x_PoseMovement(int server, int time, unsigned int movement, int duration, int finished) {}
void AngleVectors(const vec_t *angles, vec_t *forward, vec_t *right, vec_t *up) {}
const float AngleSubtract(const float a, const float b) { return a - b; }
const float AngleNormalize180(const float a) { return a; }

static int timer(const char *name, int flags, int user)
{
    static clientInfo_t info;
    static animation_t animation;
    static cod2xAnimationState_t state;
    static entityState_t entity;
    vec3_t goals[8];
    memset(&info, 0, sizeof(info));
    memset(&state, 0, sizeof(state));
    memset(&entity, 0, sizeof(entity));
    snprintf(animation.name, sizeof(animation.name), "%s", name);
    info.legs.animation = &animation;
    entity.clientNum = 2;
    entity.eFlags = flags;
    animations.anim_user = user;
    player.legsTimer = 700;
    BG_Cod2xControllerGoals(&entity, &info, goals, 0, &state);
    return player.legsTimer;
}

int main(void)
{
    assert(timer("pb_stand_grenade_throw", 0, 1) == 700);
    assert(timer("pb_stand_grenade_throw", 4, 1) == 0);
    assert(timer("pb_stand_grenade_throw", 8, 1) == 0);
    assert(timer("pb_crouch_grenade_throw", 4, 1) == 700);
    assert(timer("pb_crouch_grenade_throw", 0, 1) == 0);
    assert(timer("pb_stand_reload", 4, 1) == 700);
    /* The players a page only watches belong to another server. */
    assert(timer("pb_stand_grenade_throw", 4, 0) == 700);

    printf("CoD2x leg timer on a browser host: pass\n");
    return 0;
}
