/* Included by src/PC/gfx_d3d/r_image_load_obj.c in the browser build (COD2_HOSTED). */
            if (image->mapType == 4) {
                int depth = fileHeader->dimensions[2] >> mipLevel;
                mipPixels *= depth > 0 ? depth : 1;
            }
