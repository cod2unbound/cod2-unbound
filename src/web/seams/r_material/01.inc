/* Included by src/PC/gfx_d3d/r_material.c in the browser build (COD2_HOSTED). */
        if (Material_IsUiLikeName(name)) {
            MaterialHandle alias = Material_TryAliasWithoutExtension(name, imageTrack);
            if (alias)
                return alias;
        }
