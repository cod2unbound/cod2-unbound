/* Included by src/Mac/DirectX_9/CDirect3DDevice.c in the browser build (COD2_HOSTED). */
    if (stride == 0x18)
        texOffset = 0x10;
    if (stride == 0x40 && (void *)dev->streams[0] == (void *)dx.smodelCacheVb) {
        colorOffset = 0x18;
        texOffset = 0x1c;
        normalOffset = 0x0c;
    }
    if (dx7World) {
        texOffset = 0x10;
        lightmapOffset = 0x18;
    }
