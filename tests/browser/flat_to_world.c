/* Icons in the world after a flat picture. The glow and the sun's glare end with the flat
 * matrices loaded. With an odd display size the client then sends its viewport again, and head
 * icons and objective markers follow. They have to be drawn with the view's matrices. */
#include "PC/gfx_d3d/rb_backend.c"
#undef NDEBUG
#include <assert.h>

r_backEndGlobals_t backEnd;
materialCommands_t tess;
DxState dxState;
DxGlobals dx;
vidConfig_t vidConfig = {.width = 1280, .height = 657};
void *imp_vidConfig = &vidConfig, *imp_dx = &dx;
int alwaysfails;
static dvar_t renderer;
dvar_t *r_rendererInUse = &renderer;
static Material icon;
static int sprites;

int R_SceneScaled(void) { return 0; }
void RB_EndSurface(void) { tess.indexCount = 0; }
void RB_BeginSurface(const Material *material, MaterialTechniqueType tech, int lightmap)
{
    tess.material = material;
    tess.techType = tech;
}

void RB_TessEntity(const GfxEntity *sprite)
{
    const GfxCodeMatrices *active = &backEnd.codeMatrixStack[backEnd.codeMatrixStackLevel];

    assert(!backEnd.projection2D && sprite->customMaterial == &icon);
    assert(!memcmp(&active->view.matrix[0], &backEnd.viewParms->viewMatrix, sizeof(D3DMATRIX)));
    assert(!memcmp(&active->projection.matrix[0], &backEnd.viewParms->projectionMatrix, sizeof(D3DMATRIX)));
    ++sprites;
}

static void viewport(int width, int height)
{
    GfxCmdSetViewport cmd = {0};
    GfxRenderCommandExecState exec = {.cmd = &cmd};

    cmd.header.byteCount = sizeof(cmd);
    cmd.viewport.width = width;
    cmd.viewport.height = height;
    RB_SetViewportCmd(&exec);
    assert(!backEnd.projection2D && backEnd.viewportIsDirty);
    assert(backEnd.sceneViewport.width == width && backEnd.sceneViewport.height == height);
}

static void sprite(void)
{
    GfxCmdDrawSprite cmd = {0};
    GfxRenderCommandExecState exec = {.cmd = &cmd};

    cmd.header.byteCount = sizeof(cmd);
    cmd.material = &icon;
    RB_DrawSpriteCmd(&exec);
}

int main(void)
{
    static GfxViewParms view;
    const GfxCodeMatrices *active = &backEnd.codeMatrixStack[0];

    dxState.renderTargetWidth = 1280;
    dxState.renderTargetHeight = 657;
    dxState.viewportBehavior = GFX_USE_VIEWPORT_FULL;

    /* A menu before the first map: there is no view yet. */
    RB_Set2D();
    viewport(1280, 657);

    for (int i = 0; i < 16; ++i) {
        ((float *)&view.viewMatrix)[i] = 100.0f + (float)i;
        ((float *)&view.projectionMatrix)[i] = 200.0f + (float)i;
    }
    backEnd.viewParms = &view;

    /* The flat matrices are whole: a copy of the wrong length put another matrix's row in. */
    RB_Set2D();
    assert(backEnd.projection2D);
    assert(active->projection.matrix[0]._11 == 2.0f / 1280.0f && active->projection.matrix[0]._12 == 0.0f);
    assert(active->projection.matrix[0]._22 == -2.0f / 657.0f && active->projection.matrix[0]._44 == 1.0f);
    assert(!memcmp(&active->worldViewProjection, &active->projection, sizeof(active->projection)));

    sprite(); /* an even size: no viewport in between */
    assert(sprites == 1);

    RB_Set2D();
    viewport(1280, 657);
    viewport(1280, 656);
    sprite();
    sprite();
    assert(sprites == 3);
    return 0;
}
