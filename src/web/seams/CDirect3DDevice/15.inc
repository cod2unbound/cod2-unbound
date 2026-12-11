/* Included by src/Mac/DirectX_9/CDirect3DDevice.c in the browser build (COD2_HOSTED). */
        if (dev->separateAlphaBlendEnable) {
            extern int glBlendFuncSeparateEXT(unsigned, unsigned, unsigned, unsigned);
            glBlendFuncSeparateEXT(CDirect3DDevice_MapBlendFunc(dev->srcBlend),
                                   CDirect3DDevice_MapBlendFunc(dev->destBlend),
                                   CDirect3DDevice_MapBlendFunc(dev->srcBlendAlpha),
                                   CDirect3DDevice_MapBlendFunc(dev->destBlendAlpha));
        } else
