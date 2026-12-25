/* Included by src/Mac/DirectX_9/CDirect3DDevice.c in the browser build (COD2_HOSTED). */
        /* DX7 keeps the colors of the placed models blue first. The page's layer reads them so where they are. */
        if (webBluesFirst) glColorPointer(0x80E1, 0x1401, stride, vertBase + colorOffset);
        extern const dvar_t *r_rendererInUse;
        if (!r_rendererInUse || r_rendererInUse->current.integer != 2)
            glTexEnvi(GL_TEXTURE_ENV, GL_RGB_SCALE, 1);
        else {
            /* The planted bomb is its picture times a pulsing constant, and flags take their
               opacity from the picture alone. */
            enum { wholeTexture = 2, constantArg = 3 };
            extern void webgl2_set_constant_color(unsigned argb);
            if (g_textureStageState[0][D3DTSS_COLOROP] == D3DTOP_MODULATE &&
                g_textureStageState[0][D3DTSS_COLORARG1] == wholeTexture &&
                g_textureStageState[0][D3DTSS_COLORARG2] == constantArg)
                webgl2_set_constant_color(g_textureFactor);
            extern void webgl2_set_texture_alpha(int texture_only);
            webgl2_set_texture_alpha(g_textureStageState[0][D3DTSS_ALPHAOP] == D3DTOP_SELECTARG1 &&
                                     g_textureStageState[0][D3DTSS_ALPHAARG1] == wholeTexture);
        }
        /* DX7 world decals blend the stage-zero color toward white before
           multiplying the framebuffer. The white sampler is not a lightmap. */
        if (dx7World && g_textureStageState[1][D3DTSS_COLOROP] == D3DTOP_BLENDCURRENTALPHA) {
            extern struct DxState dxState;
            extern r_global_permanent_t rgp;
            enum { currentArg = 1, textureArg = 2 };
            if (g_textureStageState[1][D3DTSS_COLORARG1] == currentArg &&
                g_textureStageState[1][D3DTSS_COLORARG2] == textureArg &&
                rgp.whiteImage && dxState.samplerImage[1] == rgp.whiteImage)
                webgl2_set_material_pass(WEBGL2_MULTIPLY_CURRENT_ALPHA, 0, 0, 0);
        }
        /* Match the native front-face convention for D3DCULL_CW and CCW. */
        int cullFaces = !is2D && (dev->cullMode == 2 || dev->cullMode == 3);
        if (cullFaces) {
            glFrontFace(dev->cullMode == 2 ? 0x0901 : 0x0900);
            glEnable(0x0B44);
        }
        webgl2_set_vertex_count(MinVertexIndex + NumVertices);
