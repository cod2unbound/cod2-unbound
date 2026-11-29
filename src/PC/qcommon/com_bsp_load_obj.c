#include "common_types.h"
#include "imports.h"

extern void *Z_MallocGarbageInternal(int size);
extern void Z_FreeInternal(void *ptr);
extern int FS_FOpenFileRead(const char *filename, int *file, int uniqueFILE);
extern int FS_Read(void *buffer, int len, int f);
extern void FS_FCloseFile(fileHandle_t f);
extern unsigned int Com_BlockChecksum(const void *buffer, int length);
extern void Com_Error(int code, const char *fmt, ...);
extern char *va(const char *fmt, ...);

/* The entity text; cm_load_obj.c copies it as CMod_LoadEntityString does. */
#define COM_BSP_LUMP_ENTITIES 37

static dheader_t *comBspGlob;
static int comBspFileSize;
static unsigned int comBspChecksum;

const dheader_t *Com_GetBsp(int *fileSize, unsigned int *checksum)
{
    if (fileSize)
        *fileSize = comBspFileSize;
    if (checksum)
        *checksum = comBspChecksum;
    return comBspGlob;
}

void Com_UnloadBsp(void)
{
    Z_FreeInternal(comBspGlob);
    comBspGlob = 0;
}

void Com_LoadBsp(const char *filename)
{
    int h;
    int bytesRead;
    int i;

    comBspFileSize = FS_FOpenFileRead(filename, &h, 0);
    if (!h) {
#if defined(COD2_X64)
        Com_Error(1, "EXE_ERR_COULDNT_LOAD\x15%s", filename);
#else
        Com_Error(1, "EXE_ERR_COULDNT_LOAD%s", filename);
#endif
    }

    comBspGlob = (dheader_t *)Z_MallocGarbageInternal(comBspFileSize);
    bytesRead = FS_Read(comBspGlob, comBspFileSize, h);
    FS_FCloseFile(h);

    if (bytesRead != comBspFileSize || (unsigned int)bytesRead <= 0x13f) {
        Z_FreeInternal(comBspGlob);
        comBspGlob = 0;
#if defined(COD2_X64)
        Com_Error(1, "EXE_ERR_COULDNT_LOAD\x15%s", filename);
#else
        Com_Error(1, "EXE_ERR_COULDNT_LOAD%s", filename);
#endif
    }

    comBspChecksum = Com_BlockChecksum(comBspGlob, comBspFileSize);

    if (comBspGlob->ident != 0x50534249 || comBspGlob->version != 4) {
        /* The error's clean-up frees the map again unless it is cleared. */
        Z_FreeInternal(comBspGlob);
        comBspGlob = 0;
#if defined(COD2_X64)
        Com_Error(1, "EXE_ERR_WRONG_MAP_VERSION_NUM\x15%s", filename);
#else
        Com_Error(1, "EXE_ERR_WRONG_MAP_VERSION_NUM%s", filename);
#endif
    }

    /* The original left this loop empty, so every loader trusted the
       header's lump offsets and lengths and could read past the end of the
       file. A lump with no data may point anywhere. */
    for (i = 0; i < 39; i++) {
        lump_t *lump = &comBspGlob->lumps[i];
        long long end = (long long)lump->fileofs + (long long)lump->filelen;

        if (lump->filelen == 0)
            continue;
        if (lump->filelen > 0 && lump->fileofs >= 0 && end <= comBspFileSize)
            continue;
        /* Some custom maps were compiled with an entity lump that runs past
           the end of the file; they load when it is cut at the end of the
           file. The entity text must still end in a zero byte. */
        if (i == COM_BSP_LUMP_ENTITIES && lump->filelen > 0 && lump->fileofs >= 0 &&
            lump->fileofs < comBspFileSize) {
            lump->filelen = comBspFileSize - lump->fileofs;
            ((char *)comBspGlob)[comBspFileSize - 1] = '\0';
            continue;
        }
        Z_FreeInternal(comBspGlob);
        comBspGlob = 0;
        Com_Error(1, "Com_LoadBsp: lump %i lies outside the file %s", i, filename);
    }
}

void Com_CleanupBsp(void)
{
    if (comBspGlob) {
        Z_FreeInternal(comBspGlob);
        comBspGlob = 0;
    }
}
