#ifdef WEB_WASMFS
#include <unistd.h>

/* The startup scan walks every IWD directory twice. Seeking on an OPFS
 * stream crosses threads even when the next record is only a few bytes away.
 * Keep the index for later lookups if it fits the shared budget. */
typedef struct {
    unz_s archive;
    FILE *directory;
    void *bytes;
    unsigned retained;
} WebIndexedArchive;

enum { UNZ_DIRECTORY_BUDGET = 8 * 1024 * 1024 };
static unsigned retainedDirectoryBytes;

static void unzWebCacheDirectory(WebIndexedArchive *index)
{
    unz_s *s = &index->archive;
    if (!s->size_central_dir || s->size_central_dir > UNZ_DIRECTORY_BUDGET ||
        s->size_central_dir > s->central_pos)
        return;

    index->bytes = malloc(s->size_central_dir);
    if (!index->bytes)
        return;
    if (fseek(s->file, s->central_pos - s->size_central_dir, SEEK_SET) == 0 &&
        fread(index->bytes, 1, s->size_central_dir, s->file) == s->size_central_dir)
        index->directory = fmemopen(index->bytes, s->size_central_dir, "rb");
    if (!index->directory) {
        free(index->bytes);
        index->bytes = NULL;
    }
}

static void unzWebReleaseDirectory(unzFile file)
{
    WebIndexedArchive *index = (WebIndexedArchive *)file;
    if (index->directory) {
        if (index->retained) {
            __atomic_fetch_sub(&retainedDirectoryBytes, index->retained, __ATOMIC_RELAXED);
            index->retained = 0;
        }
        fclose(index->directory);
        free(index->bytes);
        index->directory = NULL;
        index->bytes = NULL;
    }
}

/* Only the archive being indexed needs temporary space above the budget.
 * A reopened handle reads its directory independently and can outlive us. */
void unzWebFinishIndex(unzFile file)
{
    WebIndexedArchive *index = (WebIndexedArchive *)file;
    if (!index->directory || index->retained)
        return;

    unsigned size = index->archive.size_central_dir;
    unsigned used = __atomic_fetch_add(&retainedDirectoryBytes, size, __ATOMIC_RELAXED);
    if (used + size <= UNZ_DIRECTORY_BUDGET) {
        index->retained = size;
    } else {
        __atomic_fetch_sub(&retainedDirectoryBytes, size, __ATOMIC_RELAXED);
        unzWebReleaseDirectory(file);
    }
}

/* Each refill already has an absolute offset. Going through buffered stdio
 * would also read the next 1 KiB across the worker boundary at every seek. */
static int unzWebReadBlock(file_in_zip_read_info_s *info, unsigned bytes)
{
    off_t pos = (off_t)info->pos_in_zipfile + info->byte_before_the_zipfile;
    ssize_t got = pread(fileno(info->file), info->read_buffer, bytes, pos);
    return got == (ssize_t)bytes ? UNZ_OK : UNZ_ERRNO;
}

/* Fetch the local header and the first compressed block together. Validate
 * the fixed header with the same parser as the ordinary file path. The local
 * extra field can differ in length from the central directory's copy. */
static int unzWebOpenEntry(unz_s *s, file_in_zip_read_info_s **result, uInt *sizeVar,
                           uLong *extraOffset, uInt *extraSize, unsigned *loaded)
{
    unsigned bytes = s->cur_file_info.compressed_size;
    if (bytes > UNZ_BUFSIZE)
        bytes = UNZ_BUFSIZE;
    unsigned total = UNZ_LOCAL_HEADER_SIZE + s->cur_file_info.size_filename + bytes;
    char *block = (char *)malloc(total);
    if (!block)
        return UNZ_INTERNALERROR;

    *loaded = 0;
    off_t base = (off_t)s->cur_file_info_internal.offset_curfile + s->byte_before_the_zipfile;
    ssize_t got = pread(fileno(s->file), block, total, base);
    FILE *header = got == (ssize_t)total ? fmemopen(block, UNZ_LOCAL_HEADER_SIZE, "rb") : NULL;
    int err;
    if (header) {
        unz_s view = *s;
        view.file = header;
        view.cur_file_info_internal.offset_curfile = 0;
        view.byte_before_the_zipfile = 0;
        err = unzlocal_CheckCurrentFileCoherencyHeader(&view, sizeVar, extraOffset, extraSize);
        fclose(header);
        if (err == UNZ_OK) {
            *extraOffset += s->cur_file_info_internal.offset_curfile;
            if (*extraSize < bytes)
                *loaded = bytes - *extraSize;
        }
    } else {
        err = unzlocal_CheckCurrentFileCoherencyHeader(s, sizeVar, extraOffset, extraSize);
    }
    if (err != UNZ_OK) {
        free(block);
        return err;
    }

    *result = (file_in_zip_read_info_s *)calloc(1, sizeof(**result));
    if (!*result) {
        free(block);
        return UNZ_INTERNALERROR;
    }
    (*result)->read_buffer = block;
    return UNZ_OK;
}

static void unzWebPrimeEntry(file_in_zip_read_info_s *readInfo, unsigned sizeVar, unsigned loaded)
{
    if (loaded) {
        readInfo->stream.next_in = (Bytef *)readInfo->read_buffer + UNZ_LOCAL_HEADER_SIZE + sizeVar;
        readInfo->stream.avail_in = loaded;
        readInfo->pos_in_zipfile += loaded;
        readInfo->rest_read_compressed -= loaded;
    }
}
#endif

static unz_s *unzHostAlloc(void)
{
#ifdef WEB_WASMFS
    return (unz_s *)calloc(1, sizeof(WebIndexedArchive));
#else
    return (unz_s *)malloc(sizeof(unz_s));
#endif
}
