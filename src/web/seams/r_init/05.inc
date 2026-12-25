/* Included by src/PC/gfx_d3d/r_init.c in the browser build (COD2_HOSTED). */
            extern const dvar_t *r_rendererPreference;
            int renderer = r_rendererPreference->current.integer == 2 ? 2 : 1;
            ri.Dvar_SetInt(r_rendererInUse, renderer);
            ri_printf(0, "Using Direct3D %d code path in WebGL 2.\n", renderer == 2 ? 7 : 9);
            R_GetBrowserRenderSize(&width, &height);
#if COD2_HOSTED
            R_FitBrowserRenderSize(&width, &height);
#endif
