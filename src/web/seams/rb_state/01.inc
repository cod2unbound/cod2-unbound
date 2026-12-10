/* Included by src/PC/gfx_d3d/rb_state.c in the browser build (COD2_HOSTED). */
    int floatDepth = newTargetId == R_RENDERTARGET_FLOAT_Z;
    int wasFloatDepth = dxState.renderTargetId == R_RENDERTARGET_FLOAT_Z;
    int filterTarget = newTargetId >= R_RENDERTARGET_BLURRED_SCREEN && newTargetId <= R_RENDERTARGET_PINGPONG_1;
    int wasFilterTarget = dxState.renderTargetId >= R_RENDERTARGET_BLURRED_SCREEN &&
                          dxState.renderTargetId <= R_RENDERTARGET_PINGPONG_1;
