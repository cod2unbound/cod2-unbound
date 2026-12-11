/* Included by src/Mac/DirectX_9/CDirect3DDevice.c in the browser build (COD2_HOSTED). */
    extern int sdl_gl_width, sdl_gl_height;
    dev->viewportW = sdl_gl_width;
    dev->viewportH = sdl_gl_height;
    glViewport(0, 0, sdl_gl_width, sdl_gl_height);
