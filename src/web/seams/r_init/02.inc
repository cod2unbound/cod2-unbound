/* Included by src/PC/gfx_d3d/r_init.c in the browser build (COD2_HOSTED). */
EMSCRIPTEN_KEEPALIVE void cod2_web_exit_fullscreen(void)
{
    if (r_fullscreen) ri.Dvar_SetBool(r_fullscreen, 0);
}

/* The picture stays as it is; only a later start of the renderer reads this. */
EMSCRIPTEN_KEEPALIVE void cod2_web_enter_fullscreen(void)
{
    if (r_fullscreen) ri.Dvar_SetBool(r_fullscreen, 1);
}
