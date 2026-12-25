/* Exercise the multiplayer compass with two distinct snapshots and a fixed
 * heading. Record draw calls rather than depending on texture blending. */
#include "PC/cgame_mp/cg_compassfriendlies_mp.c"
#include <assert.h>

cg_t cgArray[1];
_Alignas(cgs_t) unsigned char cgsArray[sizeof(cgs_t)];
static centity_t entities[4];
centity_t *cg_entities = entities;
static snapshot_t oldSnap, newSnap;
static Material direction, dot, friendly, enemy;

#define SETTING(name, number) \
    static const dvar_t name = { .current.value = number }; \
    static const dvar_t *name##Ptr = &name; \
    const dvar_t **dvar_##name = &name##Ptr
SETTING(compassSize, 1);
SETTING(compassMinRange, 0);
SETTING(compassMaxRange, 700);
SETTING(compassMinSaturation, 0);
SETTING(compassClampDist, 1000);
SETTING(compassClampSaturation, 0.5f);
SETTING(compassPingFadeTime, 2);
SETTING(compassFade, 1);

float CG_FadeHudMenu(const dvar_t *fade, int start, int duration) { return 1; }
void CG_UpdateCompPointerOrientation(void) {}
void CG_ApplySplitScreenCompassScale(float *x, float *y, float *w, float *h) {}
const float vectoyaw(const vec_t *v) { assert(v[1] == 0 && v[0] > 0); return 0; }
const float AngleNormalize360(const float angle) { return angle; }
const vec_t Vec2Normalize(vec_t *v)
{
    assert(v[1] == 0 && v[0] > 0);
    float len = v[0];
    v[0] = 1;
    return len;
}

static int arrows, friends, enemies;
static float friendAlpha, enemyAlpha, friendY, expectedAngle;
void UI_DrawHandlePic(float x, float y, float w, float h, int ha, int va,
                      const vec_t *color, MaterialHandle mat)
{
    assert(mat == &enemy && x == 45 && y == 25);
    enemies++;
    enemyAlpha = color[3];
}

void CG_DrawRotatedPic(float x, float y, float w, float h, int ha, int va,
                       float angle, const vec_t *color, MaterialHandle mat)
{
    assert(angle == expectedAngle);
    assert(x == 45 && (mat == &friendly || mat == &direction));
    if (mat == &direction) arrows++;
    else {
        friends++;
        friendY = y;
        friendAlpha = color[3];
    }
}

static void draw(int time)
{
    rectDef_t area = {0, 0, 100, 100, 1, 1};
    vec4_t color = {1, 1, 1, 1};
    cg->time = time;
    friends = arrows = enemies = 0;
    friendAlpha = enemyAlpha = -1;
    CG_DrawCompassFriendlies(&area, NULL, color);
}

static void checkMarkers(int packed, int heading)
{
    memset(cg->compassActors, 0, sizeof(cg->compassActors));
    newSnap.numEntities = packed ? 0 : 1;
    newSnap.entities[0].number = 1;
    newSnap.ps.iCompassFriendInfo = packed ? (1 | (511 << 6) | (255 << 15)) : 0;
    // A heading byte represents 1/256 turn. Pick a view that keeps the
    // relative angle in [0, 360) even when the heading byte is negative.
    cg->refdefViewAngles[1] = 179;
    float yaw = heading * (360.0f / 256);
    expectedAngle = cg->refdefViewAngles[1] - yaw;
    if (packed)
        newSnap.ps.iCompassFriendInfo |= (unsigned int)(unsigned char)heading << 24;
    else
        entities[1].lerpAngles[1] = yaw;
    draw(9999);
    assert(!friends && arrows == 1 && !enemies);
    cg->time = 10000;
    vec3_t pos = {320, 0, 0};
    for (int i = 0; i < 4; ++i)
        CG_CompassAddWeaponPingInfo(&entities[i], pos, 100);
    assert(!cg->compassActors[0].beginFadeTime && !cg->compassActors[3].beginFadeTime);
    draw(10000);
    assert(friends == 1 && arrows == 0 && enemies == 1);
    assert(friendY == (packed ? 1.25f : 35.0f));
    assert(friendAlpha == 1 && enemyAlpha == 1);
    draw(10100);
    assert(friendAlpha == 1 && enemyAlpha == 1);
    draw(11100);
    assert(friends == 1 && arrows == 1 && enemies == 1);
    assert(friendAlpha == 0.5f && enemyAlpha == 0.5f);
    draw(12100);
    assert(friends == 1 && arrows == 1 && enemies == 1);
    assert(friendAlpha == 0 && enemyAlpha == 0);
    draw(12101);
    assert(!friends && arrows == 1 && !enemies);
    cg->bgs.clientinfo[0].team = 0;
    draw(12102);
    assert(!friends && !arrows && !enemies);
    cg->bgs.clientinfo[0].team = 1;
}

int main(void)
{
    cg->snap = &oldSnap;
    cg->nextSnap = &newSnap;
    cgs->media.friendMaterials[0] = &direction;
    cgs->media.friendMaterials[1] = &dot;
    cgs->media.compassping_friendlyfiring = &friendly;
    cgs->media.compassping_enemyfiring = &enemy;
    for (int i = 0; i < 4; ++i) {
        entities[i].nextState.number = i;
        entities[i].nextState.eType = 1;
        cg->bgs.clientinfo[i].infoValid = 1;
        cg->bgs.clientinfo[i].team = i == 0 ? 1 : i;
    }
    entities[1].lerpOrigin[0] = 160;
    for (int heading = -128; heading < 128; ++heading) {
        checkMarkers(0, heading);
        checkMarkers(1, heading);
    }
    puts("PASS compass snapshot, teams, position and fade");
    return 0;
}
