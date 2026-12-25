/* Included by src/Mac/DirectX_9/CDirect3DDevice.c in the browser build (COD2_HOSTED). */
    if (webgl2_glow_uses_second_sampler()) {
        IDirect3DBaseTexture9 *texture = g_boundTextures[1];
        GLenum target = CDirect3DDevice_GetTextureTarget(texture);
        glActiveTextureARB(GL_TEXTURE1_ARB);
        CDirect3DDevice_UpdateTextureIfNeeded(texture);
        CDirect3DDevice_BindTextureTarget(target, CDirect3DDevice_GetTextureGLId(texture));
        CDirect3DDevice_ApplySamplerState(1, target);
        glActiveTextureARB(GL_TEXTURE0_ARB);
    }
    webgl2_set_coverage_pass(webAlphaAA && !dev->alphaBlendEnable);
