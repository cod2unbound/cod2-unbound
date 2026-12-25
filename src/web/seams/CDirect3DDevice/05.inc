/* Included by src/Mac/DirectX_9/CDirect3DDevice.c in the browser build (COD2_HOSTED). */
    extern DxGlobals dx;
    if (dx.maxAnisotropy > 1) {
        int filtered = minFilter == D3DTEXF_ANISOTROPIC || magFilter == D3DTEXF_ANISOTROPIC;
        int samples = filtered ? (int)g_samplerState[sampler][D3DSAMP_MAXANISOTROPY] : 1;
        glTexParameteri(target, 0x84fe /* GL_TEXTURE_MAX_ANISOTROPY_EXT */, samples);
    }
