/* The record of installed downloads, server-downloads.txt in fs_homepath
 * (FS_RecordDownload in src/PC/qcommon/files.c), and the check a file from the
 * game connection passes before it is installed (FS_SV_DownloadProblem).
 *
 * The record's first line is exactly "cod2-unbound-downloads 1"; each further
 * line is "<size> <game path>" with forward slashes. A record that is missing
 * or not ours is started again; a link in its place is never written through;
 * a file that is not in place is not recorded. Files are made with the
 * engine's own file layer (com_fileaccess.c, linked in). */
#include "common_types.h"
#include "imports.h"
#include "PC/qcommon/com_fileaccess.h"
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static int failures;

#define CHECK(expr)                                                        \
    do {                                                                   \
        if (!(expr)) {                                                     \
            fprintf(stderr, "%s:%d: failed: %s\n", __FILE__, __LINE__, #expr); \
            ++failures;                                                    \
        }                                                                  \
    } while (0)

static char home[1024];
static dvar_t homeDvar;
const dvar_t *fs_homepath = &homeDvar;

FILE *FS_FileOpen(const char *filename, const char *mode);
void Com_Printf(const char *fmt, ...) { (void)fmt; }
int Com_sprintf(char *dest, int size, const char *fmt, ...)
{
    va_list ap;
    int n;
    va_start(ap, fmt);
    n = vsnprintf(dest, (size_t)size, fmt, ap);
    va_end(ap);
    return n;
}
void I_strncpyz(char *dest, const char *src, int destsize) { snprintf(dest, (size_t)destsize, "%s", src); }
/* As the engine builds it: base/game/qpath with a trailing separator. */
void FS_BuildOSPath(const char *base, const char *game, const char *qpath, char *ospath, size_t capacity)
{
    snprintf(ospath, capacity, "%s/%s%s/", base, game, qpath);
}

#include "download_record_source.h"

static void write_file(const char *relative, const char *data, size_t size)
{
    char path[1100];
    FILE *f;
    snprintf(path, sizeof(path), "%s/%s", home, relative);
    f = fopen(path, "wb");
    if (f) {
        fwrite(data, 1, size, f);
        fclose(f);
    }
}

static char *read_file(const char *path)
{
    static char text[4096];
    FILE *f = fopen(path, "rb");
    size_t n = f ? fread(text, 1, sizeof(text) - 1, f) : 0;
    if (f)
        fclose(f);
    text[n] = '\0';
    return text;
}

int main(int argc, char **argv)
{
    char record[1100], victim[1100], expected[512];
    static char archive[1234];
    struct stat info;

    if (argc != 2) {
        fprintf(stderr, "usage: download_record <empty folder>\n");
        return 2;
    }
    mkdir(argv[1], 0755);
    if (!realpath(argv[1], home))
        return 2;
    homeDvar.current.string = home;
    snprintf(record, sizeof(record), "%s/server-downloads.txt", home);
    snprintf(victim, sizeof(victim), "%s.own", home);
    mkdir(home, 0755);
    snprintf(expected, sizeof(expected), "%s/main", home);
    mkdir(expected, 0755);

    memset(archive, 'x', sizeof(archive));
    memcpy(archive, "PK\3\4", 4);
    write_file("main/zz_coastal_pack.iwd", archive, sizeof(archive));
    write_file("main/zz_second.a1b2c3d4.iwd", archive, 1000);

    /* The first file: the header and its line. */
    FS_RecordDownload("main/zz_coastal_pack.iwd");
    CHECK(!strcmp(read_file(record), "cod2-unbound-downloads 1\n1234 main/zz_coastal_pack.iwd\n"));
    /* The next is added; a backslash becomes a forward slash. */
    FS_RecordDownload("main\\zz_second.a1b2c3d4.iwd");
    CHECK(!strcmp(read_file(record), "cod2-unbound-downloads 1\n1234 main/zz_coastal_pack.iwd\n"
                                     "1000 main/zz_second.a1b2c3d4.iwd\n"));
    /* A file that is not in place is not recorded; nor is a name with a line end. */
    FS_RecordDownload("main/zz_absent.iwd");
    FS_RecordDownload("main/zz_coastal_pack.iwd\n9 main/x.iwd");
    CHECK(!strstr(read_file(record), "absent") && !strstr(read_file(record), "x.iwd"));

    /* A record that is not ours is started again. */
    write_file("server-downloads.txt", "something else\n1 main/zz_other.iwd\n", 35);
    FS_RecordDownload("main/zz_coastal_pack.iwd");
    CHECK(!strcmp(read_file(record), "cod2-unbound-downloads 1\n1234 main/zz_coastal_pack.iwd\n"));

    /* A link in its place is not written through. */
    unlink(record);
    {
        FILE *f = fopen(victim, "wb");
        fputs("the player's own file\n", f);
        fclose(f);
    }
    CHECK(symlink(victim, record) == 0);
    FS_RecordDownload("main/zz_coastal_pack.iwd");
    CHECK(!strcmp(read_file(victim), "the player's own file\n"));
    CHECK(lstat(record, &info) == 0 && S_ISREG(info.st_mode));
    CHECK(!strcmp(read_file(record), "cod2-unbound-downloads 1\n1234 main/zz_coastal_pack.iwd\n"));
    unlink(victim);

    /* The check before a file from the game connection is installed. */
    CHECK(FS_SV_DownloadProblem("main/zz_coastal_pack.iwd", 1234) == NULL);
    CHECK(FS_SV_DownloadProblem("main/zz_coastal_pack.iwd", 0) == NULL);
    CHECK(FS_SV_DownloadProblem("main/zz_coastal_pack.iwd", 1300) != NULL);
    write_file("main/zz_page.iwd", "<html>not a map</html>", 22);
    CHECK(FS_SV_DownloadProblem("main/zz_page.iwd", 22) != NULL);
    write_file("main/zz_empty.iwd", "", 0);
    CHECK(FS_SV_DownloadProblem("main/zz_empty.iwd", 0) != NULL);
    CHECK(FS_SV_DownloadProblem("main/zz_absent.iwd", 10) != NULL);

#ifdef HAVE_SAME_FILES
    /* The check after a copy: the same bytes, whatever is at the new name. */
    {
        static char large[8192];
        char first[1100], second[1100];
        memset(large, 'y', sizeof(large));
        snprintf(first, sizeof(first), "%s/main/zz_first.iwd", home);
        snprintf(second, sizeof(second), "%s/main/zz_copy.iwd", home);
        write_file("main/zz_first.iwd", large, sizeof(large));
        CHECK(!FS_SameFiles(first, second));
        write_file("main/zz_copy.iwd", large, sizeof(large));
        CHECK(FS_SameFiles(first, second));
        write_file("main/zz_copy.iwd", large, sizeof(large) - 1);
        CHECK(!FS_SameFiles(first, second));
        large[sizeof(large) - 1] = 'z';
        write_file("main/zz_copy.iwd", large, sizeof(large));
        CHECK(!FS_SameFiles(first, second));
        unlink(second);
        mkdir(second, 0755);
        CHECK(!FS_SameFiles(first, second));
    }
#endif

    if (failures) {
        fprintf(stderr, "%d checks failed\n", failures);
        return 1;
    }
    return 0;
}
