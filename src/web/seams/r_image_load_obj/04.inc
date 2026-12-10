/* Included by src/PC/gfx_d3d/r_image_load_obj.c in the browser build (COD2_HOSTED). */
    if ((fileData[5] & 8) &&
        !Image_ValidVolumeFile((const GfxImageFileHeader *)fileData, fileLen - sizeof(GfxImageFileHeader))) {
        Com_Printf("^1ERROR: invalid or unsupported volume image '%s'\n", filepath);
        FS_FreeFile(imageFile);
        return 0;
    }
