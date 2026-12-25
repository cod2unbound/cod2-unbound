/* Included by src/Mac/DirectX_9/CDirect3DDevice.c in the browser build (COD2_HOSTED). */
    extern GfxWorld s_world;
    extern DxGlobals dx;
    webBluesFirst = 0;
    /* A pushed projection overrides the base HUD transform. In CoD2x the
       flare can follow a 2D pass, with projection2D still set on the backend. */
    if (is2D && backEndState->codeMatrixStackLevel > 0) {
        is2D = 0;
        usesLightmap = stride == 0x44;
    }
    int dx7World = !is2D && stride == 0x20 && (void *)dev->streams[0] == (void *)s_world.vd.worldVb;
    usesLightmap |= dx7World;
