/* Included by src/Mac/DirectX_9/CDirect3DSurface.c in the browser build (COD2_HOSTED). */
HRESULT CDirect3DSurface_CopyBackBuffer(const void *source, void *destination, int linear)
{
    const CDirect3DSurfaceImpl *back = source;
    CDirect3DSurfaceImpl *surface = destination;
    unsigned texture;
    if (!back || !surface || surface->surfaceType != TEXTURE_SURFACE ||
        !CDirect3DSurface_GetGLBlitInfo(surface, &texture, NULL, NULL))
        return (HRESULT)0x8876086c;
    int rgba8 = surface->format == D3DFMT_A8R8G8B8 || surface->format == D3DFMT_X8R8G8B8;
    if (!webgl2_copy_backbuffer(texture, surface->level, rgba8, back->width, back->height,
                                surface->width, surface->height, linear))
        return (HRESULT)0x8876086c;
    surface->isDirty = 0;
    return 0;
}

void Web_SetSurfaceSize(void *surface, int width, int height)
{
    CDirect3DSurfaceImpl *back = surface;
    back->width = width;
    back->height = height;
}
