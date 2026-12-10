/* Included by src/PC/gfx_d3d/rb_state.c in the browser build (COD2_HOSTED). */
    if (floatDepth || wasFloatDepth || filterTarget || wasFilterTarget) {
        extern int CDirect3DSurface_GetGLBlitInfo(const void *, unsigned *, unsigned *, unsigned *);
        extern void R_Error(errorParm_t level, const char *format, ...);
        unsigned texture = 0;
        dx = (DxGlobals *)imp_dx;
        renderTarget = &dx->renderTargets[newTargetId];
        if (((floatDepth || filterTarget) && !CDirect3DSurface_GetGLBlitInfo(renderTarget->colorSurface, &texture, NULL, NULL)) ||
            !(floatDepth ? webgl2_set_float_z_texture(texture, renderTarget->width, renderTarget->height) :
                           webgl2_set_filter_texture(texture))) {
            R_Error(ERR_DROP, "Could not bind WebGL render target %d", newTargetId);
            return;
        }
    }
