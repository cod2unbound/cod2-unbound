/* The file supplies whole DXT levels, already laid out in block rows.
 * Define each GL level directly while the file is alive. The same GL entry
 * point decodes on hosts without S3TC. Never retain a pointer into the file. */
void Host_UploadDxtLevel(void *texture, unsigned int level, const void *data, unsigned int bytes)
{
    CDirect3DTextureClean *tex = texture;
    if (!tex || level >= tex->levelCount || tex->pixelData || !data)
        return;

    UINT32 width = tex->width >> level, height = tex->height >> level;
    if (!width) width = 1;
    if (!height) height = 1;
    if (bytes != MacOpenGLUtils_GetLevelSizeInBytes(width, height, 1, &tex->format))
        return;

    bool create;
    GLenum internal, format, type;
    MacOpenGLUtils_GetOpenGLTextureType(&create, &internal, &format, &type, tex->format);
    int previous;
    glGetIntegerv(GL_TEXTURE_BINDING_2D, &previous);
    glBindTexture(GL_TEXTURE_2D, tex->texIDStorage);
    glCompressedTexImage2DARB(GL_TEXTURE_2D, level, internal, width, height, 0, bytes, data);
    glBindTexture(GL_TEXTURE_2D, previous);
}
