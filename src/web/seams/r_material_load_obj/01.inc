/* Included by src/PC/gfx_d3d/r_material_load_obj.c in the browser build (COD2_HOSTED). */
    if (strcmp(name, "colorMapPostSunSampler") == 0 || strcmp(name, "skySampler") == 0)
        return 1; /* secondary texture in the glow programs */
    /* Keep the technique's detail binding when the compatibility shader has no CTAB. */
    if (strcmp(name, "detailMapSampler") == 0)
        return 4; /* u_detail in the WebGL surface program */
