/* Included by src/PC/gfx_d3d/rb_state.c in the browser build (COD2_HOSTED). */
    int sceneDepth = newTargetId == R_RENDERTARGET_FLOAT_Z || newTargetId == R_RENDERTARGET_DYNAMICSHADOWS;
    int cookie = newTargetId == R_RENDERTARGET_SHADOWCOOKIE;
    int filter = newTargetId >= R_RENDERTARGET_BLURRED_SCREEN && newTargetId <= R_RENDERTARGET_PINGPONG_1;
    int offscreen = sceneDepth || cookie || filter;
    int wasOffscreen = dxState.renderTargetId == R_RENDERTARGET_FLOAT_Z ||
                       dxState.renderTargetId == R_RENDERTARGET_DYNAMICSHADOWS ||
                       dxState.renderTargetId == R_RENDERTARGET_SHADOWCOOKIE ||
                       (dxState.renderTargetId >= R_RENDERTARGET_BLURRED_SCREEN &&
                        dxState.renderTargetId <= R_RENDERTARGET_PINGPONG_1);
