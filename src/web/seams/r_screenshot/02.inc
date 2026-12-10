/* Included by src/PC/gfx_d3d/r_screenshot.c in the browser build (COD2_HOSTED). */
    /* WebGL exposes the current framebuffer directly. GL_FRONT and the
     * fixed-function attribute stack are desktop OpenGL only. */
    R_ClearGLErrors();
    glGetIntegerv(0x0BA2, viewport);
    ScreenWidth = viewport[2];
    ScreenHeight = viewport[3];
    webgl2_read_pixels_rgba(0, ScreenHeight - height, width, height, tempBuffer);
    readErr = glGetError();
