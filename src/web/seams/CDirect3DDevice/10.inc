/* Included by src/Mac/DirectX_9/CDirect3DDevice.c in the browser build (COD2_HOSTED). */
    extern GfxWorld s_world;
    extern DxGlobals dx;
    int dx7World = !is2D && stride == 0x20 && (void *)dev->streams[0] == (void *)s_world.vd.worldVb;
    usesLightmap |= dx7World;
