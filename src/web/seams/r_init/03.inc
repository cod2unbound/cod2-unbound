/* Included by src/PC/gfx_d3d/r_init.c in the browser build (COD2_HOSTED). */
static void R_WebDuplicateFont(FontHandle font, const char *name)
{
    extern int R_DuplicateFont(FontHandle, const char *);
    R_DuplicateFont(font, name);
}
