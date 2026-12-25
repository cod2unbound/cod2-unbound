/* Included by src/Mac/DirectX_9/CDirect3DDevice.c in the browser build (COD2_HOSTED). */
    for (textureIndex = 0; textureIndex < material->textureCount; ++textureIndex) {
        const MaterialTextureDef *texture = &material->textures[textureIndex];
        if (texture->semantic == 2 && texture->name && !strcmp(texture->name, "colorMap") && texture->u.image)
            return texture->u.image;
    }
