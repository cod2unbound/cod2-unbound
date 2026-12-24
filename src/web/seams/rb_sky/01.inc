/* Included by src/PC/gfx_d3d/rb_sky.c in the browser build (COD2_HOSTED). */
/* WebGL does not count what is visible, it only says yes or no. So the sun's
 * square is drawn in 4 by 4 pieces, each with a question of its own, and the
 * query's count is the number of pieces that were seen: at an edge the sun
 * fades as it does with the original's count. */
enum { SUN_SIDE = 4, SUN_PIECES = SUN_SIDE * SUN_SIDE };

/* The whole square waits in the vertex buffer, with corner 0 opposite corner 2. */
static void RB_DrawSunPieces(void *query, const Material *material, MaterialTechniqueType type, GfxColor color)
{
    materialCommands_t *tess = (materialCommands_t *)imp_tess;
    int dx7 = r_rendererInUse->current.integer == 2;
    int first = (unsigned short)(tess->vertexCount - 4);
    float from[4] = { 0.0f, 0.0f, 0.0f, 1.0f }, to[4] = { 0.0f, 0.0f, 0.0f, 1.0f };
    for (int i = 0; i < (dx7 ? 3 : 4); ++i) {
        from[i] = dx7 ? tess->verts.dx7.generic[first].xyz[i] : tess->verts.dx9.generic[first].xyzw[i];
        to[i] = dx7 ? tess->verts.dx7.generic[first + 2].xyz[i] : tess->verts.dx9.generic[first + 2].xyzw[i];
    }
    tess->vertexCount -= 4;
    tess->indexCount -= 6;
    void **table = *(void ***)query;
    for (int piece = 0; piece < SUN_PIECES; ++piece) {
        float column = (float)(piece % SUN_SIDE), row = (float)(piece / SUN_SIDE);
        RB_BeginSunSurface(material, type);
        GfxVertexDx7 *vertsDx7 = dx7 ? RB_SetTessQuadDx7(color) : NULL;
        GfxVertex *verts = dx7 ? NULL : RB_SetTessQuad(color);
        for (int i = 0; i < 4; ++i) {
            float *position = dx7 ? vertsDx7[i].xyz : verts[i].xyzw;
            float x = (column + (i < 2 ? 0.0f : 1.0f)) / SUN_SIDE;
            float y = (row + ((i == 0 || i == 3) ? 0.0f : 1.0f)) / SUN_SIDE;
            position[0] = from[0] + (to[0] - from[0]) * x;
            position[1] = from[1] + (to[1] - from[1]) * y;
            position[2] = from[2];
            if (!dx7)
                position[3] = from[3];
        }
        ((QueryIssueFn)table[6])(query, 2);
        RB_EndSurface();
        ((QueryIssueFn)table[6])(query, 1);
    }
}
