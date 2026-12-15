/* Included by src/PC/gfx_d3d/r_image_load_obj.c in the browser build (COD2_HOSTED). */
        if (usage == HOST_STATIC_DXT) {
            Host_UploadDxtLevel(image->texture.map, mipLevel - picmip, srcPtr, mipDataSize);
            srcPtr += mipDataSize;
            --mipLevel;
            continue;
        }
        if (image->mapType == 4) {
            int depth = fileHeader->dimensions[2] >> mipLevel;
            mipDataSize *= depth > 0 ? depth : 1;
        }
