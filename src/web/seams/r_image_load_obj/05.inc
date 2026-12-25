/* Only file-backed, complete 2D DXT levels can skip the CPU copy. */
    int usage = 0;
    if (!(fileHeader->flags & (4 | 8)) && fileHeader->dimensions[2] == 1)
        usage = HOST_STATIC_DXT;

    Image_Setup(image, fileHeader->dimensions[0], fileHeader->dimensions[1], fileHeader->dimensions[2],
                fileHeader->flags, usage, format);
