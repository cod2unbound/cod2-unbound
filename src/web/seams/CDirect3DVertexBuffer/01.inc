/* Included by src/Mac/DirectX_9/CDirect3DVertexBuffer.c in the browser build (COD2_HOSTED). */
    extern struct DxGlobals dx;
    extern const dvar_t *r_rendererInUse;
    /* The cache of placed models is written one model at a time. The copy on the graphics card takes the
     * same part again before it is next drawn, and keeps the rest. */
    if ((void *)_this == (void *)dx.smodelCacheVb) {
        unsigned stride = r_rendererInUse && r_rendererInUse->current.integer == 2 ? 0x18 : 0x40;
        Host_WriteModelVertices(vb->data, stride, OffsetToLock, SizeToLock);
    } else {
        Host_ForgetVertexBuffer(vb->data);
    }
