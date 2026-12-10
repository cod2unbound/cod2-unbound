/* Included by src/PC/gfx_d3d/r_image_load_obj.c in the browser build (COD2_HOSTED). */
/* Volume uploads consume all depth slices. Check their file extent and the
 * expanded staging size before entering loaders with signed byte counts. */
static Bool Image_ValidVolumeFile(const GfxImageFileHeader *header, int payloadBytes)
{
    static const byte unitBytes[] = { 0, 4, 3, 2, 1, 1, 0, 0, 0, 0, 0, 8, 16, 16 };
    unsigned format = header->format;
    int width = header->dimensions[0], height = header->dimensions[1], depth = header->dimensions[2];
    if (width <= 0 || height <= 0 || depth <= 0 || (header->flags & 4) || format >= sizeof(unitBytes) || !unitBytes[format])
        return 0;
    uint64_t remaining = payloadBytes;
    int level = (header->flags & 2) ? 0 : Image_ComputeMipCount(width, height, depth);
    for (; level >= 0; --level) {
        unsigned w = width >> level, h = height >> level, d = depth >> level;
        if (!w) w = 1;
        if (!h) h = 1;
        if (!d) d = 1;
        uint64_t size;
        if (format >= 11) {
            size = (uint64_t)((w+3)/4) * ((h+3)/4) * d * unitBytes[format];
        } else {
            uint64_t pixels = (uint64_t)w * h * d;
            if (format == 2 && pixels > 0x7fffffff / 4)
                return 0;
            size = pixels * unitBytes[format];
        }
        if (size > remaining)
            return 0;
        remaining -= size;
    }
    return 1;
}
