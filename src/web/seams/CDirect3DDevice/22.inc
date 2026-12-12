/* Included by src/Mac/DirectX_9/CDirect3DDevice.c in the browser build (COD2_HOSTED). */
    DeviceImpl *device = (DeviceImpl *)_this;
    if ((pSourceSurface == device->backBuffer || (g_RenderToShadowCookie && pSourceSurface == device->renderTarget)) &&
        pDestSurface != pSourceSurface &&
        !pSourceRect && !pDestRect) {
        extern HRESULT CDirect3DSurface_CopyBackBuffer(const void *, void *, int);
        return CDirect3DSurface_CopyBackBuffer(pSourceSurface, pDestSurface, Filter == D3DTEXF_LINEAR);
    }
