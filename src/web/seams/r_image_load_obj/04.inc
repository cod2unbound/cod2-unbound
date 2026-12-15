/* Included by src/PC/gfx_d3d/r_image_load_obj.c in the browser build (COD2_HOSTED). */
    const GfxImageFileHeader *header = (const GfxImageFileHeader *)fileData;
    int volume = header->flags & 8;
    int dxt2d = !(header->flags & (4 | 8)) && header->dimensions[2] == 1 &&
                header->format >= 11 && header->format <= 13;
    if ((volume || dxt2d) && !Image_ValidMipPayload(header, fileLen - sizeof(*header))) {
        Com_Printf("^1ERROR: invalid or unsupported %s image '%s'\n", volume ? "volume" : "DXT", filepath);
        FS_FreeFile(imageFile);
        return 0;
    }
