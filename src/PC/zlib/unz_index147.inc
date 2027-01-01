/* Loading an IWD walks the directory twice, reading integer fields one
   at a time. Snapshot just that range for the duration of both walks.
   The archive layout and all file data reads stay unchanged. */
static _Thread_local struct {
    FILE *stream;
    unsigned char *data;
    size_t size, cursor;
    long start;
} dir147;

void unzFinishDirectory147(unzFile file)
{
    if (!dir147.data || !file || ((unz_s *)file)->file != dir147.stream)
        return;
    FS_FileSeek(dir147.stream,dir147.start+(long)dir147.cursor,SEEK_SET);
    free(dir147.data);
    memset(&dir147,0,sizeof(dir147));
}

void unzStartDirectory147(unzFile file)
{
    unz_s *z = (unz_s *)file;
    if (!z || dir147.data || !z->size_central_dir || z->size_central_dir > 32*1024*1024 ||
        z->central_pos < z->size_central_dir || z->central_pos > LONG_MAX)
        return;
    long start = (long)(z->central_pos-z->size_central_dir);
    size_t size = z->size_central_dir;
    unsigned char *data = malloc(size);
    if (!data) return;
    if (FS_FileSeek(z->file,start,SEEK_SET)) { free(data); return; }
    for (size_t pos = 0; pos < size;) {
        size_t chunk = size-pos;
        if (chunk > 262144) chunk = 262144;
        if (FS_FileRead(data+pos,1,chunk,z->file) != chunk) {
            free(data);
            return;
        }
        pos += chunk;
    }
    dir147.stream = z->file;
    dir147.start = start;
    dir147.data = data;
    dir147.size = size;
    dir147.cursor = 0;
}

static int DirectorySeek147(FILE *f, long offset, int mode)
{
    if (!dir147.data || f != dir147.stream) return FS_FileSeek(f,offset,mode);
    if (mode == SEEK_SET) {
        if (offset < dir147.start) return -1;
        offset -= dir147.start;
    } else if (mode == SEEK_CUR) {
        if (offset > (long)(dir147.size-dir147.cursor)) return -1;
        offset += (long)dir147.cursor;
    } else return -1;
    if (offset < 0 || (size_t)offset > dir147.size) return -1;
    dir147.cursor = (size_t)offset;
    return 0;
}

static size_t DirectoryRead147(void *out, size_t width, size_t count, FILE *f)
{
    if (!dir147.data || f != dir147.stream) return FS_FileRead(out,width,count,f);
    if (!width || count > (dir147.size-dir147.cursor)/width) return 0;
    memcpy(out,dir147.data+dir147.cursor,count*width);
    dir147.cursor += count*width;
    return count;
}
