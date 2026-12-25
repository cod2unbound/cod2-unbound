/* A replay may never encounter a water material or a filtered draw. */
#define COD2_DRAW_TIMING 1
#include "web/draw_timing.c"
#include <assert.h>

volatile int g_lastdraw[6];

int main(void)
{
    static r_backEndGlobals_t state;
    MaterialTextureDef textures[2] = {0};
    Material material = {0};
    material.textures = textures;
    material.textureCount = 2;
    textures[1].semantic = 5;
    state.projection2D = 1;
    assert(classify(&state, &material, VERTDECL_WORLD) == OVERLAY);
    state.projection2D = 0;
    Web_BeginDrawTiming();
    Web_EndDrawTiming(&state, &material, VERTDECL_WORLD);
    assert(totals[WATER].draws == 0);
    Web_BeginDrawTiming();
    ++g_lastdraw[5];
    Web_EndDrawTiming(&state, &material, VERTDECL_WORLD);
    assert(totals[WATER].draws == 1 && totals[WORLD].draws == 0);

    textures[1].semantic = 0;
    state.currentEntity = &state.worldEntity;
    assert(classify(&state, &material, VERTDECL_WORLD) == WORLD);
    assert(classify(&state, &material, VERTDECL_GENERIC) == DYNAMIC);
    assert(classify(&state, &material, VERTDECL_STATICMODELCACHE) == MODEL);
    GfxEntity entity = {0};
    entity.reType = RT_XMODEL;
    state.currentEntity = &entity;
    assert(classify(&state, &material, VERTDECL_GENERIC) == MODEL);
    for (int i = 0; i < 59; ++i) Web_FinishDrawTimings();
    assert(totals[WATER].draws == 1);
    Web_FinishDrawTimings();
    assert(totals[WATER].draws == 0 && totals[WATER].ms == 0);
    return 0;
}
