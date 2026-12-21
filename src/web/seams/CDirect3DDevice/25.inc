/* WebGL builds its own 2D matrix. Match the native DX9 top-edge rule
 * in rb_shade.c without moving screen copies or offscreen samples. */
            extern const dvar_t *r_rendererInUse;
            extern struct DxState dxState;
            extern int rb_wholeViewportBatch;
            if (r_rendererInUse && r_rendererInUse->current.integer != 2 &&
                dxState.renderTargetId == R_RENDERTARGET_FRAME_BUFFER && !rb_wholeViewportBatch)
                ortho[13] += (2.0f / 256.0f) / orthoH;
