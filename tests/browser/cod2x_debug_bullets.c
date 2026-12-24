/* cg_debugBullets draws a cross at the hit and a line from the barrel in the browser build.
 * Run with emcc -O2 -UNDEBUG -DWEB_BUILD=1 -DCOD2_CODX=1 -w -Isrc -Isrc/headers -Isrc/web/seams -I.
 * tests/browser/cod2x_debug_bullets.c -sERROR_ON_UNDEFINED_SYMBOLS=0 -o bullets.js && node bullets.js */
#include "PC/cgame_mp/cg_weapons.c"
#include <assert.h>
#include <stdio.h>

cg_t cgArray[1];
static centity_t entities[1024];
centity_t *cg_entities = entities;
static snapshot_t snapshot;
static unsigned short barrel = 7;
weapSlot_t (*s_barrelTags[4])[64] = { (void *)&barrel };
static int enabled, lines, notes;
static vec3_t starts[4], ends[4];
int Cod2x_DebugBullets(void) { return enabled; }
void Com_Printf(const char *format, ...) { assert(strstr(format, "CG_BulletHitEvent called")); ++notes; }
void CL_AddDebugLine(const vec_t *start, const vec_t *end, const vec_t *color, qboolean depth, int duration, qboolean server)
{
    assert(lines < 4 && !depth && duration == 1000 && !server);
    memcpy(starts[lines], start, sizeof(vec3_t));
    memcpy(ends[lines++], end, sizeof(vec3_t));
}

int main(void)
{
    static const vec3_t hit = {100, 50, 10};
    cg->nextSnap = &snapshot;
    snapshot.ps.pm_flags = 0x400000; /* the shooter being watched: the line starts at the view */
    snapshot.ps.clientNum = 3;
    cg->refdef.vieworg[2] = 60;

    CG_Cod2xDebugBullet(3, hit);
    assert(!lines && !notes);
    enabled = 1;
    CG_Cod2xDebugBullet(3, hit);
    assert(lines == 4 && notes == 1);
    for (int axis = 0; axis < 3; ++axis)
        assert(starts[axis][axis] == hit[axis] - 3 && ends[axis][axis] == hit[axis] + 3);
    assert(starts[3][2] == 60 && ends[3][0] == 100);

    printf("CoD2x bullet lines: pass\n");
    return 0;
}
