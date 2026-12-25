/* Draw a world sprite with the HUD still active and with the view already in 3D. */
#include "PC/gfx_d3d/rb_backend.c"
#include <assert.h>

r_backEndGlobals_t backEnd;
materialCommands_t tess;
static GfxViewParms view;
static struct _D3DMATRIX worldMatrix;
static Material icon;
static int viewChanges, flushes, draws;

struct _D3DMATRIX *RB_GetActiveWorldMatrix(void) { return &worldMatrix; }
void MatrixIdentity44(float out[4][4]) { assert(out == worldMatrix.m); }
void RB_ChangedWorldMatrix(float scale) { assert(scale == 1.0f); }

void RB_SetMatricesForView(const GfxViewParms *parms)
{
    assert(parms == &view);
    ++viewChanges;
}

void RB_EndSurface(void)
{
    assert(backEnd.projection2D);
    tess.indexCount = 0;
    ++flushes;
}

void RB_BeginSurface(const Material *material, MaterialTechniqueType tech, int lmap)
{
    assert(!backEnd.projection2D && !tess.indexCount);
    assert(tech == TECHNIQUE_UNLIT);
    tess.material = material;
    tess.techType = tech;
}

void RB_TessEntity(const GfxEntity *sprite)
{
    assert(!backEnd.projection2D);
    assert(sprite->customMaterial == &icon && tess.material == &icon);
    assert(sprite->origin[0] == 96.0f && sprite->radius[0] == 10.0f);
    assert(sprite->minScreenRadius == 0.02f);
    ++draws;
}

int main(void)
{
    GfxCmdDrawSprite cmd = {0};
    cmd.header.byteCount = sizeof(cmd);
    cmd.material = &icon;
    cmd.pos[0] = 96.0f;
    cmd.radius = 10.0f;
    cmd.minScreenRadius = 0.02f;
    backEnd.viewParms = &view;
    for (int hud = 0; hud <= 1; ++hud) {
        GfxRenderCommandExecState exec = {0};
        exec.cmd = &cmd;
        backEnd.projection2D = hud;
        tess.indexCount = hud ? 6 : 0;
        tess.material = NULL;
        draws = flushes = viewChanges = 0;
        RB_DrawSpriteCmd(&exec);
        assert(viewChanges == hud && flushes == hud);
        assert(draws == 1 && exec.cmd == &cmd + 1);
    }
    return 0;
}
