/* Included by src/Mac/DirectX_9/CDirect3DDevice.c in the browser build (COD2_HOSTED). */
        extern const dvar_t *r_rendererInUse;
        if (!r_rendererInUse || r_rendererInUse->current.integer != 2)
            glTexEnvi(GL_TEXTURE_ENV, GL_RGB_SCALE, 1);
        /* Match the native front-face convention for D3DCULL_CW and CCW. */
        int cullFaces = !is2D && (dev->cullMode == 2 || dev->cullMode == 3);
        if (cullFaces) {
            glFrontFace(dev->cullMode == 2 ? 0x0901 : 0x0900);
            glEnable(0x0B44);
        }
