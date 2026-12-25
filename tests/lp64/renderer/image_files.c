/* See image_files.py. Loads image files through the production loader into a
 * stand-in device whose texture levels are blocks of exactly their size. */
#include "common_types.h"
#include "imports.h"
#include <ctype.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

extern Bool Image_LoadFromFile(GfxImage *image);

/* ---- the file: one in memory, or a folder ---- */

static unsigned char file[4 << 20];
static int fileSize, openFiles, quiet;
static char lastText[512];
static const char *reason = ""; /* what the console line must say */
static const char *folder;

int FS_ReadFile(const char *name, void **buffer)
{
    int size = fileSize;
    char *data = NULL;
    if (folder) {
        char path[1024];
        struct stat info;
        snprintf(path, sizeof path, "%s/%s", folder, name);
        FILE *f = fopen(path, "rb");
        if (f && !fstat(fileno(f), &info) && (data = malloc(info.st_size + 1)))
            size = (int)fread(data, 1, info.st_size, f);
        if (f) fclose(f);
    } else {
        data = malloc(size + 1); /* the engine adds one zero byte */
        memcpy(data, file, size);
    }
    *buffer = data;
    if (!data) return -1;
    data[size] = '\0';
    openFiles++;
    return size;
}
void FS_FreeFile(void *buffer) { openFiles--; free(buffer); }

/* ---- the engine services around the loader ---- */

DxGlobals dx;
r_global_permanent_t rgp;
dvar_t *r_rendererInUse;
int alwaysfails;
int R_LogEnabled(void) { return 0; }
void R_LogPrintf(const char *format, ...) {}
static vidConfig_t vidConfig;
void *imp_vidConfig = &vidConfig;
static int picmipSetting, openBlocks;

void Com_Printf(const char *format, ...)
{
    va_list list;
    va_start(list, format);
    vsnprintf(lastText, sizeof lastText, format, list);
    va_end(list);
    if (!quiet) fputs(lastText, stdout);
}
int Com_sprintf(char *to, int size, const char *format, ...)
{
    va_list list;
    va_start(list, format);
    int n = vsnprintf(to, size, format, list);
    va_end(list);
    return n >= size ? -1 : n;
}
void *Hunk_AllocateTempMemoryInternal(int size)
{
    if (size < 0 || size > 512 << 20) {
        fprintf(stderr, "OUTSIDE: a block of %d bytes\n", size);
        _exit(3);
    }
    openBlocks++;
    return malloc(size);
}
void Hunk_FreeTempMemory(void *data) { openBlocks--; free(data); }
void *__Znam(size_t size) { return malloc(size); }
void __ZdaPv(void *data) { free(data); }
void Image_PicmipForSemantic(unsigned char semantic, Picmip *picmip)
{
    picmip->platform[0] = picmip->platform[1] = picmipSetting;
}
void Image_TrackTexture(GfxImage *image, int flags, D3DFORMAT format, int width, int height, int depth) {}

/* ---- the device ---- */

static struct Level { unsigned char *at; int row, rows, slices; } levels[6][16];
static int levelCount, layerCount, created;

static int Lock(int face, int level, D3DLOCKED_RECT *to)
{
    if (level < 0 || level >= levelCount || face < 0 || face >= layerCount) return (int)0x8876086cu;
    to->Pitch = levels[face][level].row;
    to->pBits = levels[face][level].at;
    return 0;
}
static int D3DVTCC LockRect(void *t, int level, D3DLOCKED_RECT *to, void *rect, int flags) { return Lock(0, level, to); }
static int D3DVTCC LockCube(void *t, int face, int level, D3DLOCKED_RECT *to, void *rect, int flags) { return Lock(face, level, to); }
static int LockBox(void *t, int level, D3DLOCKED_BOX *to, void *box, int flags)
{
    D3DLOCKED_RECT rect;
    if (Lock(0, level, &rect)) return -1;
    to->RowPitch = rect.Pitch;
    to->SlicePitch = rect.Pitch * levels[0][level].rows;
    to->pBits = rect.pBits;
    return 0;
}
static int D3DVTCC Unlock(void *t, int level) { return 0; }
static int D3DVTCC UnlockCube(void *t, int face, int level) { return 0; }

static void *Create(GfxImage *image, int type, int width, int height, int depth, int count, int format)
{
    static void *table[24], *texture[1] = { table };
    int blocks = format == D3DFMT_DXT1 ? 8 : format == D3DFMT_DXT3 || format == D3DFMT_DXT5 ? 16 : 0;
    int unit = format == 0x15 || format == 0x16 ? 4 : format == 0x33 ? 2 : 1;
    image->mapType = type;
    image->width = width; image->height = height; image->depth = depth;
    layerCount = type == 5 ? 6 : 1;
    levelCount = 1;
    while (!count && ((width | height | depth) >> levelCount)) levelCount++;
    for (int face = 0; face < layerCount; ++face)
        for (int i = 0; i < levelCount; ++i) {
            struct Level *l = &levels[face][i];
            int w = width >> i ? width >> i : 1, h = height >> i ? height >> i : 1;
            l->slices = depth >> i ? depth >> i : 1;
            l->row = blocks ? (w + 3) / 4 * blocks : w * unit;
            l->rows = blocks ? (h + 3) / 4 : h;
            l->at = calloc(l->slices, (size_t)l->row * l->rows);
        }
    table[19] = type == 5 ? (void *)LockCube : type == 4 ? (void *)LockBox : (void *)LockRect;
    table[20] = type == 5 ? (void *)UnlockCube : (void *)Unlock;
    created++;
    return texture;
}
void Image_Create2DTexture(GfxImage *image, int w, int h, int count, DWORD usage, D3DFORMAT format, D3DPOOL pool)
{
    image->texture.map = Create(image, 3, w, h, 1, count, format);
}
void Image_Create3DTexture(GfxImage *image, int w, int h, int d, int count, DWORD usage, D3DFORMAT format, D3DPOOL pool)
{
    image->texture.map = Create(image, 4, w, h, d, count, format);
}
void Image_CreateCubeTexture(GfxImage *image, int side, int count, DWORD usage, D3DFORMAT format, D3DPOOL pool)
{
    image->texture.map = Create(image, 5, side, side, 1, count, format);
}

/* ---- loading ---- */

static unsigned long long digest;
static void Mix(const void *data, size_t size)
{
    for (const unsigned char *p = data; size--; ++p) digest = (digest ^ *p) * 1099511628211ull;
}
static int Load(const char *name)
{
    static int device[2] = { 1, 1 };
    GfxImage image = { .name = name };
    memset(&dx, 0, sizeof dx);
    dx.device = (void *)device;
    dx.canMipCubemaps = 1;
    vidConfig.maxTextureSize = 16384;
    created = openFiles = openBlocks = 0;
    lastText[0] = '\0';
    digest = 14695981039346656037ull;
    int loaded = Image_LoadFromFile(&image);
    if (openFiles || openBlocks) {
        fprintf(stderr, "OUTSIDE: %d files and %d blocks kept\n", openFiles, openBlocks);
        _exit(3);
    }
    if (created) {
        int shape[] = { image.mapType, image.width, image.height, image.depth, levelCount };
        Mix(shape, sizeof shape);
        for (int face = 0; face < layerCount; ++face)
            for (int i = 0; i < levelCount; ++i) {
                struct Level *l = &levels[face][i];
                Mix(l->at, (size_t)l->row * l->rows * l->slices);
                free(l->at);
            }
    }
    return loaded && created;
}

/* ---- the built files ---- */

enum { NO_LEVELS = 2, CUBE = 4, VOLUME = 8 };
static int bodySize; /* what the picture needs, worked out here on its own */

static void Build(int format, int flags, int w, int h, int d)
{
    static const int unit[14] = { 0, 4, 3, 2, 1, 1, 4, 3, 2, 1, 1, 8, 16, 16 };
    short sides[3] = { w, h, d };
    int top = 0;
    memset(file, 0, sizeof file);
    memcpy(file, "IWi\005", 4);
    file[4] = format;
    file[5] = flags;
    memcpy(file + 6, sides, 6);
    if (!(flags & NO_LEVELS))
        while (1 << top < w || 1 << top < h) top++;
    bodySize = 0;
    for (int i = top; i >= 0; --i) {
        int a = w >> i > 0 ? w >> i : 1, b = h >> i > 0 ? h >> i : 1;
        int size = format >= 11 ? (a + 3) / 4 * ((b + 3) / 4) * unit[format] : a * b * unit[format];
        bodySize += size * (flags & CUBE ? 6 : flags & VOLUME ? d : 1);
    }
    if (format >= 6 && format <= 10) {
        /* Zeroes are the longest code of all: 13 or 14 bits a value, 4 bytes
         * a pixel are always enough. The length that is needed is measured. */
        bodySize = bodySize * 4 + 64;
    } else {
        for (int i = 0; i < bodySize; ++i) file[28 + i] = i * 7 + 1;
    }
    fileSize = 28 + bodySize;
}

static int failures, cases;
/* In a process of its own: the old loader writes outside its blocks. */
static void Expect(const char *what, int loaded, int from, int to)
{
    fflush(stdout);
    pid_t child = fork();
    if (!child) {
        quiet = 1;
        alarm(20);
        for (int size = from; size <= to; ++size) {
            fileSize = size;
            int got = Load("built");
            if (got != loaded || (!got && (!strstr(lastText, "images/built.iwi") || !strstr(lastText, reason) || created))) {
                fprintf(stderr, "%d bytes: %s: %s\n", size, got ? "loaded" : created ? "half loaded" : "missing", lastText);
                _exit(2);
            }
        }
        _exit(0);
    }
    int status;
    waitpid(child, &status, 0);
    int good = WIFEXITED(status) && !WEXITSTATUS(status);
    printf("%s %s: %s\n", good ? "ok  " : "FAIL", what,
           good ? loaded ? "loaded" : "named and missing" : WIFSIGNALED(status) ? "ended the program" : "wrong, or outside its data");
    cases++;
    failures += !good;
}
static void Whole(const char *what, int loaded) { Expect(what, loaded, fileSize, fileSize); }

/* A file that lacks up to 16 bytes is drawn, with zeroes there; a shorter one is not. */
static void Cut(const char *what)
{
    char text[128];
    int full = fileSize;
    snprintf(text, sizeof text, "%s, whole or up to 16 bytes short", what);
    Expect(text, 1, full - 16 > 28 ? full - 16 : 28, full);
    if (full - 17 >= 28) {
        snprintf(text, sizeof text, "%s, cut at every other byte", what);
        Expect(text, 0, 1, full - 17);
    }
}

static void Filled(void)
{
    Build(11, 0, 16, 16, 1);
    fflush(stdout);
    pid_t child = fork();
    if (!child) {
        quiet = 1;
        fileSize -= 9;
        int first = Load("built");
        unsigned long long lacking = digest;
        memset(file + fileSize, 0, 9);
        fileSize += 9;
        _exit(!(first && Load("built") && digest == lacking));
    }
    int status;
    waitpid(child, &status, 0);
    printf("%s the bytes that lack are zeroes\n", status ? "FAIL" : "ok  ");
    cases++;
    failures += status != 0;
}

#ifndef PICTURE_KINDS
#define PICTURE_KINDS 4
#endif
static int Damaged(void)
{
    static const char *names[14] = { 0, "32-bit", "24-bit", "16-bit", "8-bit", "alpha", "packed 32-bit", "packed 24-bit",
                                     "packed 16-bit", "packed 8-bit", "packed alpha", "DXT1", "DXT3", "DXT5" };
    char text[128];
    for (int format = 1; format <= 13; ++format) {
        int packed = format >= 6 && format <= 10;
        for (int kind = 0; kind < PICTURE_KINDS; ++kind) {
            static const char *kinds[4] = { "levels", "no levels", "cube map", "layers" };
            if (packed ? kind == 1 || kind == 3 : kind == 3 && format == 2) continue;
            Build(format, kind == 1 ? NO_LEVELS : kind == 2 ? CUBE : kind == 3 ? NO_LEVELS | VOLUME : 0, 8, 8, kind == 3 ? 4 : 1);
            snprintf(text, sizeof text, "%s, %s", names[format], kinds[kind]);
            if (packed) {
                /* The shortest length that loads; the loader must stay inside at all of them. */
                int full = fileSize, low = 28;
                Whole(text, 1);
                fflush(stdout);
                int link[2];
                if (pipe(link)) abort();
                pid_t child = fork();
                if (!child) {
                    quiet = 1;
                    for (fileSize = low; fileSize < full && !Load("built"); ++fileSize) ;
                    if (write(link[1], &fileSize, sizeof fileSize) != sizeof fileSize) _exit(1);
                    _exit(0);
                }
                close(link[1]);
                int shortest = 0;
                if (read(link[0], &shortest, sizeof shortest) != sizeof shortest) shortest = 0;
                close(link[0]);
                waitpid(child, NULL, 0);
                int good = shortest > 28 + 16 && shortest < full;
                printf("%s %s, short: refused below %d of %d bytes\n", good ? "ok  " : "FAIL", text, shortest, full);
                cases++;
                failures += !good;
                if (good) {
                    snprintf(text, sizeof text, "%s, %s, cut at every byte", names[format], kinds[kind]);
                    Expect(text, 0, 1, shortest - 1);
                    snprintf(text, sizeof text, "%s, %s, every longer length", names[format], kinds[kind]);
                    Expect(text, 1, shortest, full);
                }
            } else {
                Cut(text);
            }
        }
    }
    Filled();
    Build(14, 0, 8, 8, 1); Whole("an unknown format", 0);
    Build(0, 0, 8, 8, 1); Whole("format 0", 0);
    Build(1, 0, 0, 8, 1); fileSize = 4096; Whole("no width", 0);
    Build(11, 0, 8, 8, 1); file[9] = 0x80; Whole("a negative height", 0);
    Build(4, NO_LEVELS, 20000, 1, 1); Whole("larger than the device takes", 0);
    Build(1, NO_LEVELS, 8, 8, 1); file[7] = 0x7f; file[9] = 0x7f; Whole("sizes whose product overflows", 0);
    Build(6, 0, 8, 8, 1); file[6] = file[8] = 0; file[7] = file[9] = 0x20; Whole("a small packed file that promises 8192 x 8192", 0);
    Build(4, CUBE, 16, 4, 1); fileSize = 2000; Whole("a cube map whose sides differ", 0);
    Build(2, NO_LEVELS | VOLUME, 8, 8, 4); Whole("24-bit with layers", 0);
    Build(6, VOLUME, 8, 8, 4); Whole("packed with layers", 0);
    Build(6, NO_LEVELS, 8, 8, 1); Whole("packed without levels", 0);
    Build(6, 0, 12, 8, 1); Whole("packed with an odd level", 0);
    for (int seed = 0; seed < 3; ++seed) {
        Build(6 + seed, 0, 32, 32, 1);
        for (int i = 28; i < fileSize; ++i) file[i] = (i * 2654435761u >> 13) + seed;
        Whole("packed, any bytes", 1);
    }
    /* Good files that must stay: they are drawn today. */
    Build(4, 0, 5, 3, 1); Whole("sides that are no powers of two, with levels", 1);
    Build(11, 0, 24, 12, 1); Whole("DXT1, 24 x 12, with levels", 1);
    Build(6, 0, 16, 2, 1); Whole("packed, 16 x 2", 1);
    Build(6, 0, 1, 1, 1); Whole("packed, 1 x 1", 1);
    Build(1, NO_LEVELS, 1, 1, 1); fileSize += 500; Whole("longer than needed", 1);
    picmipSetting = 2;
    Build(13, 0, 64, 32, 1); Cut("DXT5 at a lower texture quality");
    Build(7, 0, 32, 32, 1); Whole("packed 24-bit at a lower texture quality", 1);
    Build(4, 0, 20000, 4, 1); picmipSetting = 1; Whole("too large only at full texture quality", 1);
    /* The unpacked picture would need more bytes than an int can count. */
    Build(6, 0, 8, 8, 1); file[6] = file[8] = 0xfe; file[7] = file[9] = 0x7f;
    reason = "larger than"; Whole("a packed picture of more than 2 GB at a lower texture quality", 0); reason = "";
    printf("%d of %d as expected\n", cases - failures, cases);
    return failures != 0;
}

int main(int argc, char **argv)
{
    static dvar_t renderer;
    r_rendererInUse = &renderer;
    if (argc < 3) return Damaged();
    /* <folder> <texture quality>: one name a line in, "name result digest" out */
    char line[256];
    folder = argv[1];
    picmipSetting = atoi(argv[2]);
    quiet = 1;
    while (fgets(line, sizeof line, stdin)) {
        line[strcspn(line, "\n")] = '\0';
        int loaded = Load(line);
        printf("%s\t%s\t%016llx\n", line, loaded ? "loaded" : "missing", digest);
        if (!loaded) fprintf(stderr, "%s", lastText);
        fflush(stdout);
    }
    return 0;
}
