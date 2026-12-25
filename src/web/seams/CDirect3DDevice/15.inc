/* Included by src/Mac/DirectX_9/CDirect3DDevice.c in the browser build (COD2_HOSTED). */
        /* D3DRS_BLENDOPALPHA is kept in alphaSrcBlend. */
        webgl2_set_blend_operation(dev->blendOp, dev->separateAlphaBlendEnable ? dev->alphaSrcBlend : dev->blendOp);
        if (dev->separateAlphaBlendEnable) {
            extern int glBlendFuncSeparateEXT(unsigned, unsigned, unsigned, unsigned);
            glBlendFuncSeparateEXT(CDirect3DDevice_MapBlendFunc(dev->srcBlend),
                                   CDirect3DDevice_MapBlendFunc(dev->destBlend),
                                   CDirect3DDevice_MapBlendFunc(dev->srcBlendAlpha),
                                   CDirect3DDevice_MapBlendFunc(dev->destBlendAlpha));
        } else
