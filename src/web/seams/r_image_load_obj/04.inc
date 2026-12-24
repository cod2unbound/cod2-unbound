/* Included by src/PC/gfx_d3d/r_image_load_obj.c in the browser build (COD2_HOSTED). */
    const GfxImageFileHeader *header = (const GfxImageFileHeader *)fileData;
    /* The browser's loaders step over every slice of a volume; the check that
     * follows for all pictures counts one for each level. */
    if ((header->flags & 8) && !(header->flags & 4) &&
        !Image_ValidMipPayload(header, fileLen - (int)sizeof(*header))) {
        Com_Printf("^1ERROR: invalid or unsupported volume image '%s'\n", filepath);
        FS_FreeFile(imageFile);
        return 0;
    }
