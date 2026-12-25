/* Optional game-thread measurements. Never wait for the GPU. */
#include "common_types.h"
#include <emscripten/emscripten.h>
#include <stdio.h>
#include <string.h>

enum drawPath { OVERLAY, WORLD, MODEL, DYNAMIC, WATER, PATH_COUNT };
static struct {
    unsigned draws;
    double ms;
} totals[PATH_COUNT];

/* RB_DrawIndexedPrim increments this even on the fixed function path.
 * A pass skipped by the primitive limits leaves it alone. */
extern volatile int g_lastdraw[6];
static int previousDraw;
static double started;

static enum drawPath classify(const r_backEndGlobals_t *state, const Material *material,
                              MaterialVertexDeclType decl)
{
    if (state->projection2D) return OVERLAY;
    for (unsigned i = 0; i < material->textureCount; ++i)
        if (material->textures[i].semantic == 5) return WATER;
    if (decl == VERTDECL_WORLD) return WORLD;
    if (decl == VERTDECL_STATICMODELCACHE) return MODEL;
    const GfxEntity *entity = state->currentEntity;
    if (entity && entity != &state->worldEntity &&
        (entity->reType == RT_DOBJ || entity->reType == RT_XMODEL || entity->reType == RT_STATICMODEL))
        return MODEL;
    return DYNAMIC;
}

void Web_BeginDrawTiming(void)
{
    previousDraw = g_lastdraw[5];
    started = emscripten_get_now();
}

void Web_EndDrawTiming(const r_backEndGlobals_t *state, const Material *material,
                       MaterialVertexDeclType decl)
{
    double elapsed = emscripten_get_now() - started;
    if (previousDraw == g_lastdraw[5]) return;
    enum drawPath path = classify(state, material, decl);
    ++totals[path].draws;
    totals[path].ms += elapsed;
}

void Web_FinishDrawTimings(void)
{
    static unsigned frames;
    if (++frames != 60) return;
#if COD2_DRAW_TIMING
    printf("[draw] 60 frames (calls, CPU ms) 2D %u %.3f world %u %.3f models %u %.3f "
           "dynamic %u %.3f water %u %.3f\n",
           totals[OVERLAY].draws, totals[OVERLAY].ms, totals[WORLD].draws, totals[WORLD].ms,
           totals[MODEL].draws, totals[MODEL].ms, totals[DYNAMIC].draws, totals[DYNAMIC].ms,
           totals[WATER].draws, totals[WATER].ms);
#endif
    memset(totals, 0, sizeof(totals));
    frames = 0;
}
