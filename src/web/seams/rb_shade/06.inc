/* Included by src/PC/gfx_d3d/rb_shade.c in the browser build (COD2_HOSTED). */
#if COD2_DRAW_TIMING
        extern void Web_EndDrawTiming(const r_backEndGlobals_t *, const Material *, MaterialVertexDeclType);
        Web_EndDrawTiming(backEnd, material, vertDeclType);
#endif
        webgl2_set_material_shaders(NULL, NULL, NULL);
        webgl2_set_gaussian_pass(0, NULL);
        webgl2_set_material_pass(0, 0, 0, 0);
