#include "com_random.h"
#include "common_types.h"
#include "PC/shared_calls.h"
#if COD2_HOSTED
#include "com_files/01.inc"
#include "www_download.h"
#endif
#include "imports.h"
#include "PC/qcommon/com_fileaccess.h"
#if COD2_WINDOWS_NATIVE
#include "win32/win_paths.h"
#include "win32/win_files.h"
#endif
#if COD2_RECONCILED && defined(COD2_CODX) && COD2_CODX
#include "../qcommon/cod2x_policy.h"
#include "../qcommon/cod2x.h"
#if defined(COD2_X64) && COD2_X64
#include "../server_mp/cod2x_server.h"
#endif
#if defined(COD2_CODX_147) && COD2_CODX_147
extern int Cod2x_Sha256File(const char *path, char hex[65]);
#endif
extern int Dvar_GetInt(const char *dvarName);
#ifndef DEDICATED
#include "../qcommon/cod2x_features.h"
#include "../qcommon/net_hardening.h"
extern clientConnection_t *clc;
extern int cl_connectedToPureServer;
extern const char *CL_GetConfigString(int index);
#endif
#endif
#include <ctype.h>
#include <stdarg.h>
#include <string.h>
/* dvar globals */
extern const dvar_t *com_sv_running;

#if !defined(COD2_X64)
extern int rand(void);
#endif
extern int unzOpenCurrentFile(unzFile file);
#ifdef WEB_WASMFS
extern void unzWebFinishIndex(unzFile file);
#endif
extern unzFile unzReOpen(const char *path, unzFile file);
extern int unzReadCurrentFile(unzFile file, voidp buf, unsigned int len);
extern int unzSetCurrentFileInfoPosition(unzFile file, long unsigned int pos);
extern long int unztell(unzFile file);

int fs_numServerIwds = 0x0;
int fs_packFiles = 0x0;
#if COD2_RECONCILED
const char *fs_defaultConfigName = "default_mp.cfg";
#endif

extern char fs_gamedir[256];
extern const dvar_t *fs_debug;
extern const dvar_t *fs_homepath;
extern const dvar_t *fs_basepath;
extern const dvar_t *fs_basegame;
extern const dvar_t *fs_cdpath;
extern const dvar_t *fs_copyfiles;
extern const dvar_t *fs_gameDirVar;
extern const dvar_t *fs_restrict;
extern searchpath_t *fs_searchpaths;
extern int fs_loadStack;
extern int fs_packFiles;
extern int fs_fakeChkSum;
extern int fs_checksumFeed;
/* The shared data snapshot reserves 74 entries (Mac ABI). Native allocation
 * and every traversal use Windows' 50 ordinary + 13 stream slots; the final
 * ten storage entries are deliberately unreachable. */
extern fileHandleData_t fsh[74];
#if COD2_RECONCILED
#define FS_NORMAL_HANDLES 50
#else
#define FS_NORMAL_HANDLES 60
#endif
#define FS_FIRST_STREAM_HANDLE (FS_NORMAL_HANDLES + 1)
#define FS_TOTAL_HANDLES (FS_FIRST_STREAM_HANDLE + 13)
extern int fs_numServerIwds;
extern int fs_serverIwds[1024];
extern char *fs_serverIwdNames[1024];
extern int fs_numServerReferencedIwds;
extern int fs_serverReferencedIwds[1024];
extern char *fs_serverReferencedIwdNames[1024];
extern int com_fileAccessed;
extern const dvar_t *fs_useOldAssets;
extern const dvar_t *fs_ignoreLocalized;
extern char lastValidBase[COD2_OSPATH];
extern char lastValidGame[256];
extern void *imp_com_sv_running;
static char szIwdLanguageName[2][64];
static int iString;
extern void Hunk_FreeTempMemory(void *buf);
extern void *Hunk_AllocateTempMemoryInternal(int size);
extern void FS_DisplayPath(qboolean bLanguageCull);
extern int SEH_GetCurrentLanguage(void);
extern const char * SEH_GetLanguageName(const int iLanguage);
extern int FS_GetModList(char *listbuf, int bufsize);
extern void *Z_MallocInternal(int size);
extern const char *Dvar_GetString(const char *name);
extern const char *va(const char *fmt, ...);
extern void Com_Error(int code, const char *fmt, ...);
extern void Z_FreeInternal(void *ptr);
#if !COD2_HOSTED
extern const dvar_t *Dvar_RegisterInt(const char *dvarName, int value, int min, int max, unsigned short flags);
extern const dvar_t *Dvar_RegisterBool_mac(const char *dvarName, int value, unsigned short flags);
extern const dvar_t *Dvar_RegisterString_mac(const char *dvarName, const char *value, unsigned short flags);
#endif
extern const char *Sys_DefaultCDPath(void);
extern const char *Sys_DefaultInstallPath(void);
extern const char *Sys_DefaultHomePath(void);
extern void Com_Printf(const char *fmt, ...);
extern const char *Com_GetExtensionSubString(const char *filename);
extern void Com_StartupVariable(const char *match);
extern void SEH_InitLanguage(void);
extern void SEH_Init_StringEd(void);
extern void SEH_UpdateLanguageInfo(void);
extern void FS_SetRestrictions(void);
extern void I_strncpyz(char *dest, const char *src, int destsize);
extern qboolean Com_SafeMode(void);
extern void Cbuf_AddText(const char *text);
extern void Com_ReadCDKey(void);
extern void FS_AddCommands(void);
extern void Dvar_ClearModified(const dvar_t *dvar);
extern void Dvar_SetString(const dvar_t *dvar, const char *value);
#if !COD2_HOSTED
extern void Dvar_SetBool(const dvar_t *dvar, qboolean value);
#endif
extern void FS_PureServerSetLoadedIwds(const char *iwdSums, const char *iwdNames);
extern int Com_sprintf(char *dest, int size, const char *fmt, ...);
extern int Sys_DirectoryHasContents(const char *path);
extern char **Sys_ListFiles(const char *directory, const char *extension, const char *filter, int *numfiles, qboolean wantsubs);
extern void Sys_FreeFileList(char **list);
extern int I_strncmp(const char *s0, const char *s1, int n);
extern char *I_strlwr(char *s);
extern unzFile unzOpen(const char *path);
extern int unzGetGlobalInfo(unzFile file, unz_global_info *pglobal_info);
extern int unzGetCurrentFileInfo(unzFile file, unz_file_info *pfile_info, char *szFileName, uLong fileNameBufferSize, double *extraField, uLong extraFieldBufferSize, char *szComment, uLong commentBufferSize);
extern int unzGetCurrentFileInfoPosition(unzFile file, long unsigned int *pos);
extern int unzGoToFirstFile(unzFile file);
extern int unzGoToNextFile(unzFile file);
extern unsigned int Com_BlockChecksum(const void *buffer, int length);
extern unsigned int Com_BlockChecksumKey(void *buffer, int length, int key);
extern qboolean SEH_GetLanguageIndexForName(const char *pszLanguageName, int *piLanguageIndex);
extern void qsort(void *base, size_t nmemb, size_t size, int (*compar)(const void *, const void *));

extern size_t FS_FileRead(void *ptr, size_t size, size_t nitems, FILE *stream);
extern size_t FS_FileWrite(const void *ptr, size_t size, size_t nitems, FILE *stream);
extern void *malloc(size_t size);
extern void free(void *ptr);
extern int remove(const char *path);
extern DWORD GetFileAttributesA(LPCSTR lpFileName);
extern BOOL SetFileAttributesA(LPCSTR lpFileName, DWORD dwFileAttributes);
extern void Sys_StreamSeek(fileHandle_t f, int offset, int origin);

static qboolean bLanguagesListed;

qboolean FS_Initialized(void);
void FS_CheckFileSystemStarted(void);
int FS_LoadStack(void);
qboolean FS_UseSearchPath(const searchpath_t *pSearch);
qboolean FS_LanguageHasAssets(int iLanguage);
long int FS_HashFileName(const char *fname, int hashSize);
fileHandle_t FS_HandleForFile(qboolean streamThread);
FILE *FS_FileForHandle(fileHandle_t f);
qboolean FS_CreatePath(char *OSPath);
void FS_Remove(const char *osPath);
qboolean FS_FilenameCompare(const char *s1, const char *s2);
qboolean FS_PureIgnoresExtension(const char *extension);
void FS_ResetFiles(void);
void FS_ConvertPath(char *s);
void FS_ShutdownServerIwdNames(void);
void FS_ShutdownServerReferencedIwds(void);
Bool FS_RegisterDvars(void);
void FS_ClearIwdReferences(void);
const char *GetBspExtension(void);
void FS_FreeFile(void *buffer);
void FS_FreeFileList(const char **list, int allocTrackType);
int FS_filelength(fileHandle_t f);
void FS_FCloseFile(fileHandle_t h);
void FS_Shutdown(qboolean closemfp);
int FS_Read(void *buffer, int len, fileHandle_t h);
int FS_Write(const void *buffer, int len, fileHandle_t h);
int FS_Seek(fileHandle_t f, long int offset, int origin);
int FS_FTell(fileHandle_t f);
void FS_Flush(fileHandle_t f);
static Bool __attribute_regparm__(3) FS_SanitizeFilename(const char *filename, char *sanitizedName, unsigned int sanitizedNameSize);
static void __attribute_regparm__(3) FS_BuildOSPath_Internal(const char *base, const char *game, const char *qpath, char *ospath, size_t capacity, qboolean streamThread);
void FS_BuildOSPath(const char *base, const char *game, const char *qpath, char *ospath, size_t capacity);
qboolean FS_FileExists(const char *file);
const char *FS_ShortOSFilePath(const char *filename);
int FS_GetFileOsPath(const char *filename, char *ospath, size_t capacity);
void FS_DisplayPath(qboolean bLanguageCull);
void FS_Path_f(void);
void FS_FullPath_f(void);
void FS_Printf(fileHandle_t h, const char *fmt, ...);
const char **FS_ListFilteredFiles(searchpath_t *searchPath, const char *path, const char *extension, const char *filter, FsListBehavior behavior, int *numfiles, int allocTrackType);
const char **FS_ListFiles(const char *path, const char *extension, FsListBehavior behavior, int *numfiles, int allocTrackType);
int FS_GetFileList(const char *path, const char *extension, FsListBehavior behavior, char *listbuf, int bufsize);
void FS_SortFileList(const char **filelist, int numfiles);
fileHandle_t FS_OpenFileOverwrite(const char *qpath);
static int iwdsort(const float *a, const float *b);
static void FS_AddIwdFilesForGameDirectory(const char *path, const char *pszGameFolder);
static void __attribute_regparm__(3) FS_AddGameDirectory(const char *path, const char *dir, qboolean bLanguageDirectory, int iLanguage);
void FS_CopyFile(char *fromOSPath, char *toOSPath);
static int __attribute_regparm__(3) FS_FOpenFileRead_Internal(const char *filename, fileHandle_t *file, qboolean uniqueFILE, qboolean streamThread, qboolean fsOnly);
int FS_FOpenFileRead(const char *filename, fileHandle_t *file, qboolean uniqueFILE);
int FS_FOpenFileReadStream(const char *filename, fileHandle_t *file, qboolean uniqueFILE);
qboolean FS_TouchFile(const char *name);
int FS_ReadFile(const char *qpath, void **buffer);
fileHandle_t FS_FOpenFileWrite(const char *filename);
qboolean FS_WriteFile(const char *qpath, const void *buffer, int size);
fileHandle_t FS_FOpenTextFileWrite(const char *filename);
fileHandle_t FS_FOpenFileAppend(const char *filename);
int FS_FOpenFileByMode(const char *qpath, fileHandle_t *f, fsMode_t mode);
void FS_Startup(const char *gameName);
void FS_Restart(int checksumFeed);
qboolean FS_ConditionalRestart(int checksumFeed);
void FS_InitFilesystem(void);
void FS_IwdArrived(void);
int FS_DownloadMatchesServer(const char *osPath, const char *remoteName);
static int fs_iwdArrived;
#if COD2_RECONCILED && defined(COD2_CODX) && COD2_CODX && !defined(DEDICATED)
/* An archive is mounted only because the current non-pure server references it. */
static int fs_connectionIwdMounted;

int FS_ConnectionIwdMounted(void)
{
    return fs_connectionIwdMounted;
}
#endif

qboolean FS_Initialized(void)
{
    return fs_searchpaths != 0;
}

void FS_CheckFileSystemStarted(void)
{
}

int FS_LoadStack(void)
{
    return fs_loadStack;
}

qboolean FS_UseSearchPath(const searchpath_t *pSearch)
{
    if (!pSearch->bLocalized)
        return 1;

    if (fs_ignoreLocalized->current.enabled)
        return 0;

    if (pSearch->language != SEH_GetCurrentLanguage())
        return 0;

    return 1;
}

qboolean FS_LanguageHasAssets(int iLanguage)
{
    searchpath_t *sp;
    for (sp = fs_searchpaths; sp; sp = (searchpath_t *)(uintptr_t)sp->next) {
        if (sp->bLocalized && sp->language == iLanguage)
            return 1;
    }
    return 0;
}

extern int ___tolower(int c);
long int FS_HashFileName(const char *fname, int hashSize)
{
    int hash, i, letter;
    char c;

    hash = 0;
    i = 119;
    c = fname[0];
    while (c) {
        letter = ___tolower((signed char)c);
        if (letter == '.')
            break;
        if (letter == '\\')
            letter = '/';
        hash += letter * i;
        c = fname[i - 118];
        i++;
    }

    hash = (hash >> 20) ^ (hash ^ (hash >> 10));
    return hash & (hashSize - 1);
}

fileHandle_t FS_HandleForFile(qboolean streamThread)
{
    int first, count, i;

    if (streamThread) {
        first = FS_FIRST_STREAM_HANDLE;
        count = 13;
    } else {
        first = 1;
        count = FS_NORMAL_HANDLES;
    }

    if (!fsh[first].handleFiles.file.o) {
        return first;
    }

    for (i = 1; i < count; i++) {
        if (!fsh[first + i].handleFiles.file.o) {
            return first + i;
        }
    }

    for (i = 1; i < FS_TOTAL_HANDLES; i++) {
        Com_Printf((const char *)"FILE %2i: '%s'\n", i, fsh[i].name);
    }
    Com_Error(1, (const char *)"\x15"
                               "FS_HandleForFile: none free");
    return -1;
}

FILE *FS_FileForHandle(fileHandle_t f)
{
#if defined(__x86_64__) || defined(__aarch64__) || defined(_M_X64) || COD2_WINDOWS_NATIVE

    return (FILE *)fsh[f].handleFiles.file.o;
#else
    return *(FILE **)((byte *)fsh + f * 284);
#endif
}

extern char *strstr(const char *, const char *);
extern void Sys_Mkdir(const char *path);
extern void Com_Printf(const char *fmt, ...);
qboolean FS_CreatePath(char *OSPath)
{
    char *ofs;

    if (strstr(OSPath, "..") || strstr(OSPath, "::")) {
        Com_Printf("WARNING: refusing to create relative path \"%s\"\n", OSPath);
        return 1;
    }

    for (ofs = OSPath + 1; *ofs; ofs++) {
#if COD2_SYSTEM_SDK
        if (*ofs == '/') {
            *ofs = '\0';
            Sys_Mkdir(OSPath);
            *ofs = '/';
        }
#else
        if (*ofs == '\\') {   /* OSPath is Windows-native, so the separator is '\', not '/' */
            *ofs = '\0';
            Sys_Mkdir(OSPath);
            *ofs = '\\';
        }
#endif
    }
    return 0;
}

void FS_Remove(const char *osPath)
{
#if COD2_APPLE_SDK && defined(COD2_X64)
    FS_RemoveOSPath(osPath);
#else
    remove(osPath);
#endif
}

extern Bool I_islower(int c);
qboolean FS_FilenameCompare(const char *s1, const char *s2)
{
    int c1, c2;

    do {
        c1 = (signed char)*s1++;
        c2 = (signed char)*s2++;

        if (I_islower(c1))
            c1 -= 0x20;
        if (I_islower(c2))
            c2 -= 0x20;

        if (c1 == '\\' || c1 == ':')
            c1 = '/';
        if (c2 == '\\' || c2 == ':')
            c2 = '/';

        if (c1 != c2)
            return -1;
    } while (c1);

    return 0;
}

extern int stricmp(const char *, const char *);
extern int I_stricmp(const char *, const char *);
#if defined(COD2_X64)
extern int I_strnicmp(const char *, const char *, size_t);
#else
extern int I_strnicmp(const char *, const char *, int);
#endif
extern char *CopyStringInternal(const char *in);
qboolean FS_PureIgnoresExtension(const char *extension)
{

    if (*extension == '.')
        extension++;

    if (!stricmp(extension, "cfg"))
        return 1;
    if (!I_stricmp(extension, "menu"))
        return 1;
#if !COD2_RECONCILED
    if (!I_stricmp(extension, "str"))
        return 1;
    if (!I_stricmp(extension, "roq"))
        return 1;
#endif
    if (!I_stricmp(extension, ".dm_NETWORK_PROTOCOL_VERSION"))
        return 1;
    return 0;
}

void FS_ResetFiles(void)
{
    fs_loadStack = 0;
}

void FS_ConvertPath(char *s)
{
    while (*s) {
        if (*s == '\\' || *s == ':')
            *s = '/';
        s++;
    }
}

void FS_ShutdownServerIwdNames(void)
{
    int i;
    for (i = 0; i < fs_numServerIwds; i++) {
        if (fs_serverIwdNames[i])
            Z_FreeInternal(fs_serverIwdNames[i]);
        fs_serverIwdNames[i] = 0;
    }
    fs_numServerIwds = 0;
}

void FS_ShutdownServerReferencedIwds(void)
{
    int i;
    for (i = 0; i < fs_numServerReferencedIwds; i++) {
        if (fs_serverReferencedIwdNames[i])
            Z_FreeInternal(fs_serverReferencedIwdNames[i]);
        fs_serverReferencedIwdNames[i] = 0;
    }
    fs_numServerReferencedIwds = 0;
}

Bool FS_RegisterDvars(void)
{
    const char *homePath;

#if COD2_RECONCILED && defined(COD2_CODX) && COD2_CODX && !defined(DEDICATED)
    /* CoD2x src/shared/iwd.cpp: each file-system start begins a new fs_processedList log. */
    Cod2x_IwdLogRotate();
#endif
    if (fs_debug)
        return 0;

#if defined(COD2_CODX_147) && COD2_CODX_147
    Dvar_RegisterInt("fs_cod2xInstallPath", 0, 0, 2, 0x1000);
#endif
    fs_debug = Dvar_RegisterInt("fs_debug", 0, 0, 2, 0x1000);
#if COD2_WINDOWS_NATIVE
    /* These roots were bound before engine initialization. Configs and mods
     * cannot redirect writes or turn on the legacy copy-to-install path. */
    fs_copyfiles = Dvar_RegisterBool_mac("fs_copyfiles", 0, 0x1050);
    fs_cdpath = Dvar_RegisterString_mac("fs_cdpath", "", 0x1050);
    fs_basepath = Dvar_RegisterString_mac("fs_basepath", WIN_DATA_ROOT, 0x1050);
    fs_homepath = Dvar_RegisterString_mac("fs_homepath", WIN_USER_ROOT, 0x1050);
#else
    fs_copyfiles = Dvar_RegisterBool_mac("fs_copyfiles", 0, 0x1010);
    fs_cdpath = Dvar_RegisterString_mac("fs_cdpath", Sys_DefaultCDPath(), 0x1010);
    fs_basepath = Dvar_RegisterString_mac("fs_basepath", Sys_DefaultInstallPath(), 0x1010);
    fs_basegame = Dvar_RegisterString_mac("fs_basegame", "", 0x1010);
    fs_useOldAssets = Dvar_RegisterBool_mac("fs_useOldAssets", 0, 0x1000);

    homePath = Sys_DefaultHomePath();
    if (!homePath || !homePath[0]) {
#if defined(__x86_64__) || defined(__aarch64__) || defined(_M_X64) || COD2_WINDOWS_NATIVE

        homePath = fs_basepath->current.string;
#else
        homePath = *(const char **)(*(byte **)&fs_basepath + 8);
#endif
    }

    fs_homepath = Dvar_RegisterString_mac("fs_homepath", homePath, 0x1010);
#endif
#if COD2_WINDOWS_NATIVE
    fs_basegame = Dvar_RegisterString_mac("fs_basegame", "", 0x1010);
    fs_useOldAssets = Dvar_RegisterBool_mac("fs_useOldAssets", 0, 0x1000);
#endif
    fs_gameDirVar = Dvar_RegisterString_mac("fs_game", "", 0x101c);
    fs_restrict = Dvar_RegisterBool_mac("fs_restrict", 0, 0x1010);
    fs_ignoreLocalized = Dvar_RegisterBool_mac("fs_ignoreLocalized", 0, 0x10a0);
#if defined(COD2_X64) && COD2_X64 && defined(COD2_CODX) && COD2_CODX && !defined(DEDICATED)
    /* CoD2x src/shared/iwd.cpp FS_RegisterDvars: once, before the first search. */
    Cod2x_IwdStartup(fs_basepath->current.string);
#endif

    return 1;
}

void FS_ClearIwdReferences(void)
{
    for (searchpath_t *search = fs_searchpaths; search; search = (searchpath_t *)(uintptr_t)search->next) {
        if (search->pack)
            search->pack->referenced = 0;
    }
}

const char *GetBspExtension(void)
{
    const char *ext = Dvar_GetString((const char *)"gfx_driver");
    if (*ext)
        return va("%sbsp", ext);
    return va((const char *)"d3dbsp");
}

void FS_FreeFile(void *buffer)
{
    fs_loadStack--;
    Hunk_FreeTempMemory(buffer);
}

void FS_FreeFileList(const char **list, int allocTrackType)
{
    if (!list)
        return;

    if (*list) {
        const char **p = list;
        do {
            Z_FreeInternal((void *)*p);
            p++;
        } while (*p);
    }
    Z_FreeInternal((void *)list);
    return;
}

extern int FS_FileSeek(FILE *stream, long int offset, int origin);
int FS_filelength(fileHandle_t f)
{
    fileHandleData_t *entry = &fsh[f];
    FILE *h;
    int pos, end;


    if (entry->zipFile)
#if defined(__x86_64__) || defined(__aarch64__) || defined(_M_X64) || COD2_WINDOWS_NATIVE || defined(__EMSCRIPTEN__)

        return (int)((unz_s *)entry->handleFiles.file.z)->cur_file_info.uncompressed_size;
#else
        return *(int *)(*(byte **)entry + 0x44);
#endif

    h = entry->handleFiles.file.o;
    pos = ftell(h);
    FS_FileSeek(h, 0, 2);
    end = ftell(h);
    FS_FileSeek(h, pos, 0);
    return end;
}

extern int FS_FileClose(FILE *stream);
extern void Sys_EndStreamedFile(fileHandle_t h);
extern int unzCloseCurrentFile(unzFile file);
extern int unzClose(unzFile file);
extern void Com_Memcpy(void *dest, const void *src, int count);
extern void Com_Memset(void *dest, const int val, int count);
extern void SND_StopSounds(snd_stopsounds_arg_t fadeTime);
extern void SEH_Shutdown_StringEd(void);
extern void Cmd_RemoveCommand(const char *cmdName);
void FS_FCloseFile(fileHandle_t h)
{
    fileHandleData_t *entry = &fsh[h];

    if (entry->streamed)
        Sys_EndStreamedFile(h);

    if (entry->zipFile) {

        unzCloseCurrentFile(entry->handleFiles.file.z);
        if (entry->handleFiles.unique) {

            unzClose(entry->handleFiles.file.z);
        }
    } else if (h) {

        FS_FileClose(entry->handleFiles.file.o);
    }

    Com_Memset(entry, 0, sizeof(fileHandleData_t));
}

void FS_Shutdown(qboolean closemfp)
{
    int i;
    searchpath_t *p;
    searchpath_t *next;

    (void)closemfp;

#if !COD2_APPLE_SDK || !defined(DEDICATED)
    SND_StopSounds((snd_stopsounds_arg_t)8);
#endif
    SEH_Shutdown_StringEd();

    for (i = 1; i < FS_TOTAL_HANDLES; ++i) {
        if (fsh[i].fileSize)
            FS_FCloseFile(i);
    }

    for (p = fs_searchpaths; p; p = next) {
        next = (searchpath_t *)(uintptr_t)p->next;

        if (p->pack) {
            unzClose(p->pack->handle);
            Z_FreeInternal(p->pack->buildBuffer);
            Z_FreeInternal(p->pack);
        }

        if (p->dir)
            Z_FreeInternal(p->dir);

        Z_FreeInternal(p);
    }

    fs_searchpaths = NULL;

    Cmd_RemoveCommand("path");
    Cmd_RemoveCommand("fullpath");
    Cmd_RemoveCommand("dir");
    Cmd_RemoveCommand("fdir");
    Cmd_RemoveCommand("touchFile");
}

int FS_Read(void *buffer, int len, fileHandle_t h)
{
    fileHandleData_t *entry;
    byte *buf;
    FILE *file;
    int remaining;
    int tries;

    /* A count below zero reads nothing. The loop below and the archive read
     * take the count as unsigned, so it used to read the rest of the file
     * into the caller's buffer. */
    if (!h || len <= 0) {
        return 0;
    }

    entry = &fsh[h];
    if (entry->zipFile) {
        /* A damaged entry ends early or with an error. As with a loose file,
         * the count is what was read; most callers go by the length they asked
         * for, so what is missing reads as zeros. */
        int start = (int)unztell(entry->handleFiles.file.z);
        int got = unzReadCurrentFile(entry->handleFiles.file.z, (voidp)(buffer), len);
        if (got < 0) {
            got = (int)unztell(entry->handleFiles.file.z) - start;
        }
        if (got < len) {
            memset((byte *)buffer + got, 0, len - got);
        }
        return got;
    }

    file = entry->handleFiles.file.o;
    buf = (byte *)buffer;

    remaining = len;
    tries = 0;
    while (remaining) {
        int read = (int)FS_FileRead(buf, 1, remaining, file);
        if (!read) {
            if (tries) {
                return len - remaining;
            }
            tries = 1;
            continue;
        }

        if (read == -1) {
            if ((unsigned int)(h - FS_FIRST_STREAM_HANDLE) <= 12) {
                return -1;
            }
            Com_Error(0, "\x15"
                         "FS_Read: -1 bytes read");
        }

        buf += read;
        remaining -= read;
    }

    return len;
}

int FS_Write(const void *buffer, int len, fileHandle_t h)
{
    int tries;
    FILE *f;
    const byte *buf;
    int remaining;

    if (!h) {
        return (len = 0);
    }

    f = fsh[h].handleFiles.file.o;
    buf = (const byte *)buffer;

    if (len) {
        remaining = len;
        tries = 0;
        while (remaining) {
            int wrote = (int)FS_FileWrite(buf, 1, remaining, f);
            if (!wrote) {
                if (tries) {
                    return (len = 0);
                }
                tries = 1;
            }
            if (wrote == -1) {
                return (len = 0);
            }
            buf += wrote;
            remaining -= wrote;
        }
    }

    if (fsh[h].handleSync) {
        fflush(f);
    }

    return len;
}

int FS_Seek(fileHandle_t f, long int offset, int origin)
{
    fileHandleData_t *entry;
    int skip;

    entry = &fsh[f];

    if (entry->streamed) {
        entry->streamed = 0;
        Sys_StreamSeek(f, offset, origin);
        entry->streamed = 1;
    }

    if (!entry->zipFile) {
        int whence;

        if (origin == 0) {
            whence = 1;
        } else if (origin == 1) {
            whence = 2;
        } else if (origin == 2) {
            whence = 0;
        } else {
            return 0;
        }

        return FS_FileSeek(entry->handleFiles.file.o, offset, whence);
    }

    if (!offset) {
        if (origin == 2) {
            unzSetCurrentFileInfoPosition(entry->handleFiles.file.z, entry->zipFilePos);
            return unzOpenCurrentFile(entry->handleFiles.file.z);
        }
        if (origin == 0) {
            return 0;
        }
    }

    {
        int current = unztell(entry->handleFiles.file.z);

        if (origin == 0) {
            if (offset < 0) {
                unzSetCurrentFileInfoPosition(entry->handleFiles.file.z, entry->zipFilePos);
                unzOpenCurrentFile(entry->handleFiles.file.z);
                skip = current + offset;
            } else {
                skip = offset;
            }
        } else if (origin == 1) {
            int target = FS_filelength(f) + offset;

            if (current > target) {
                unzSetCurrentFileInfoPosition(entry->handleFiles.file.z, entry->zipFilePos);
                unzOpenCurrentFile(entry->handleFiles.file.z);
                skip = target;
            } else {
                skip = target - current;
            }
        } else if (origin == 2) {
            if (offset < current) {
                unzSetCurrentFileInfoPosition(entry->handleFiles.file.z, entry->zipFilePos);
                unzOpenCurrentFile(entry->handleFiles.file.z);
                skip = offset;
            } else {
                skip = offset - current;
            }
        } else {
            return -1;
        }
    }

#if COD2_SYSTEM_SDK
    byte scratch[4096];
#if COD2_RECONCILED
    if (skip <= 0)
#else
    if (skip < 0)
#endif
        return -1;
    while (skip > 0) {
        int chunk = skip > (int)sizeof(scratch) ? (int)sizeof(scratch) : skip;
        int got = unzReadCurrentFile(entry->handleFiles.file.z, scratch, chunk);
        if (got <= 0)
            return -1;
        skip -= got;
    }
    return 0;
#else
    return unzReadCurrentFile(entry->handleFiles.file.z, NULL, skip) ? 0 : -1;
#endif
}

int FS_FTell(fileHandle_t f)
{
    fileHandleData_t *entry = &fsh[f];

    if (entry->zipFile) {
        return unztell(entry->handleFiles.file.z);
    }

    return ftell(entry->handleFiles.file.o);
}

void FS_Flush(fileHandle_t f)
{
#    if defined(__x86_64__) || defined(__aarch64__) || defined(_M_X64) || COD2_WINDOWS_NATIVE

    fflush((FILE *)fsh[f].handleFiles.file.o);
#    else

    fflush(*(FILE **)((byte *)&fsh + f * 71 * 4));
#    endif
    return;
}

static __attribute_regparm__(3)
    Bool __attribute_regparm__(3) FS_SanitizeFilename(const char *filename, char *sanitizedName, unsigned int sanitizedNameSize)
{
    unsigned int srcIndex = 0;
    unsigned int dstIndex = 0;
    unsigned char c;

    (void)sanitizedNameSize;

    while (filename[srcIndex] == '/' || filename[srcIndex] == '\\') {
        ++srcIndex;
    }

    if (filename[srcIndex] == '\0') {
        sanitizedName[0] = '\0';
        return 1;
    }

    while ((c = (unsigned char)filename[srcIndex]) != '\0') {
        if ((c == '.' && filename[srcIndex + 1] == '.') ||
            (c == ':' && filename[srcIndex + 1] == ':')) {
            return 0;
        }

        if (c == '.') {
            unsigned char next = (unsigned char)filename[srcIndex + 1];

            if (next == '\0' || next == '/' || next == '\\') {
                ++srcIndex;
                continue;
            }
        }

        if (c == '/' || c == '\\') {
            sanitizedName[dstIndex++] = '/';
            do {
                ++srcIndex;
                c = (unsigned char)filename[srcIndex];
            } while (c == '/' || c == '\\');
            continue;
        }

        sanitizedName[dstIndex++] = (char)c;
        ++srcIndex;
    }

    sanitizedName[dstIndex] = '\0';
    return 1;
}

/* The file the game saves its settings in: the active profile's config_mp.cfg, or
   a dedicated server's config_mp_server.cfg. It is read and written in main/ only
   and never comes from an archive, whatever mod is in use. The original also took
   it from a mod's folder or any archive, so a mod or a file a server had the
   player download could replace the player's settings. */
static qboolean FS_IsSavedConfig(const char *qpath)
{
#if COD2_APPLE_SDK && defined(DEDICATED)
    return !I_stricmp(qpath, "config_mp_server.cfg");
#else
    extern const dvar_t *com_playerProfile;
    const char *profile = com_playerProfile ? com_playerProfile->current.string : "";
    int length = strlen(profile);

    return length && !I_strnicmp(qpath, "players/", 8) && !I_strnicmp(qpath + 8, profile, length) &&
           !I_stricmp(qpath + 8 + length, "/config_mp.cfg");
#endif
}

static __attribute_regparm__(3) void FS_BuildOSPath_Internal(const char *base, const char *game, const char *qpath, char *ospath, size_t capacity, qboolean streamThread)
{
    const char *useGame;
    size_t lenBase, lenGame, lenQpath;
    const char *src;
    char *dst;
    qboolean sawSlash;

    useGame = (game && game[0]) ? game : fs_gamedir;
#if COD2_RECONCILED && defined(COD2_CODX) && COD2_CODX
    useGame = Cod2x_ConfigGame(useGame, qpath);
#endif
    if (FS_IsSavedConfig(qpath))
        useGame = "main";
    lenBase = strlen(base);
    lenGame = strlen(useGame);
    lenQpath = strlen(qpath);

    /* Include both separators and the terminator. Check each part before
     * subtracting so even a short caller buffer cannot wrap the bound. */
    if (capacity > COD2_OSPATH)
        capacity = COD2_OSPATH;
    if (capacity < 3 || lenBase > capacity - 3 || lenGame > capacity - 3 - lenBase ||
        lenQpath > capacity - 3 - lenBase - lenGame) {
        if (capacity)
            ospath[0] = '\0';
        if (!streamThread)
            Com_Error(0, "The file path is too long. Move the game folder to a shorter path.\n");
        return;
    }

    memcpy(ospath, base, lenBase);
    ospath[lenBase] = '/';
    memcpy(ospath + lenBase + 1, useGame, lenGame);
    ospath[lenBase + lenGame + 1] = '/';
    memcpy(ospath + lenBase + lenGame + 2, qpath, lenQpath + 1);

    src = ospath;
    dst = ospath;
    sawSlash = 0;

    while (*src) {
        char c = *src++;

#if COD2_RECONCILED
        if (c == '\\' || c == '/') {
#else
        if (c == '\\' || c == '/'
#    ifndef _WIN32
            || c == ':'
#    endif
        ) {
#endif
            if (sawSlash) {
                continue;
            }
            *dst++ = '/';
            sawSlash = 1;
            continue;
        }
        *dst++ = c;
        sawSlash = 0;
    }
    *dst = '\0';

    return;
}

void FS_BuildOSPath(const char *base, const char *game, const char *qpath, char *ospath, size_t capacity)
{
    return FS_BuildOSPath_Internal(base, game, qpath, ospath, capacity, 0);
}

extern FILE *FS_FileOpen(const char *path, const char *mode);
extern int FS_FileClose(FILE *stream);
qboolean FS_FileExists(const char *file)
{
    char testpath[COD2_OSPATH];
    FILE *handle;

    FS_BuildOSPath(fs_homepath->current.string, fs_gamedir, file, testpath, sizeof(testpath));
    handle = FS_FileOpen(testpath, "rb");
    if (!handle)
        return 0;
    FS_FileClose(handle);
    return 1;
}

const char *FS_ShortOSFilePath(const char *filename)
{
    searchpath_t *search;
    char netpath[COD2_OSPATH];

    for (search = fs_searchpaths; search; search = (searchpath_t *)(uintptr_t)search->next) {
        FILE *handle;
        const char *base;

        if (search->bLocalized) {
            if (fs_ignoreLocalized->current.enabled) {
                continue;
            }
            if (search->language != SEH_GetCurrentLanguage()) {
                continue;
            }
        }

        if (!search->dir) {
            continue;
        }

        base = search->dir->gamedir;
#if COD2_RECONCILED
        FS_BuildOSPath_Internal(search->dir->path, base, filename, netpath, sizeof(netpath), 0);
#else
        FS_BuildOSPath_Internal(base, NULL, filename, netpath, sizeof(netpath), 0);
#endif
        handle = FS_FileOpen(netpath, "rb");
        if (handle) {
            FS_FileClose(handle);
            return va("%s/%s", base, filename);
        }
    }

    return NULL;
}

int FS_GetFileOsPath(const char *filename, char *ospath, size_t capacity)
{
    char sanitizedName[256];
    searchpath_t *search;
    FILE *file;

    if (!FS_SanitizeFilename(filename, sanitizedName, sizeof(sanitizedName)))
        return -1;

    for (search = fs_searchpaths; search; search = (searchpath_t *)(uintptr_t)search->next) {
        if (search->pack)
            continue;
        if (!search->dir)
            continue;
        if (!FS_UseSearchPath(search))
            continue;

        FS_BuildOSPath_Internal(search->dir->path, search->dir->gamedir, sanitizedName, ospath, capacity, 0);
        file = FS_FileOpen(ospath, "rb");
        if (file) {
            FS_FileClose(file);
#if COD2_APPLE_SDK && defined(COD2_X64)
            /* Callers can pass the returned OS path to APIs other than fopen. */
            char resolved[COD2_OSPATH];
            if (FS_ResolveOSPath(ospath, resolved, sizeof(resolved)) || strlen(resolved) >= capacity) return -1;
            strcpy(ospath, resolved);
#endif
            return 0;
        }
    }

    return -1;
}

void FS_DisplayPath(qboolean bLanguageCull)
{
    searchpath_t *s;
    int i;

    Com_Printf("Current language: %s\n", SEH_GetLanguageName(SEH_GetCurrentLanguage()));
    if (fs_ignoreLocalized->current.enabled) {
        Com_Printf("    localized assets are being ignored\n");
    }

    Com_Printf("Current search path:\n");
    for (s = fs_searchpaths; s; s = (searchpath_t *)(uintptr_t)s->next) {
        if (bLanguageCull && !FS_UseSearchPath(s)) {
            continue;
        }

        if (s->pack) {
            qboolean onPureList = 0;

            Com_Printf("%s (%i files)\n", s->pack->iwdFilename, s->pack->numfiles);
            if (s->bLocalized) {
                Com_Printf("    localized assets iwd file for %s\n", SEH_GetLanguageName(s->language));
            }

            for (i = 0; i < fs_numServerIwds; i++) {
                if (s->pack->checksum == fs_serverIwds[i]) {
                    onPureList = 1;
                    break;
                }
            }
#if COD2_RECONCILED
            if (fs_numServerIwds) {
                Com_Printf(onPureList ? "    on the pure list\n" : "    not on the pure list\n");
            }
#else
            Com_Printf(onPureList ? "    on the pure list\n" : "    not on the pure list\n");
#endif
        } else if (s->dir) {
            Com_Printf("%s/%s\n", s->dir->path, s->dir->gamedir);
            if (s->bLocalized) {
                Com_Printf("    localized assets game folder for %s\n", SEH_GetLanguageName(s->language));
            }
        }
    }

    Com_Printf("\nFile Handles:\n");
    for (i = 1; i < FS_TOTAL_HANDLES; i++) {
#if defined(COD2_X64)
        if (fsh[i].handleFiles.file.o) {
#else
        if (*(int *)&fsh[i].handleFiles) {
#endif
            Com_Printf("handle %i: %s\n", i, fsh[i].name);
        }
    }
}

void FS_Path_f(void)
{
    FS_DisplayPath(1);
}

void FS_FullPath_f(void)
{
    FS_DisplayPath(0);
}

void FS_Printf(fileHandle_t h, const char *fmt, ...)
{
    int tries;
    FILE *f;
    const byte *buf;
    int remaining;
    char msg[4096];
    va_list args;

    va_start(args, fmt);
    vsnprintf(msg, sizeof(msg), fmt, args);
    va_end(args);

    remaining = (int)strlen(msg);
    if (!h) {
        return;
    }

    f = fsh[h].handleFiles.file.o;
    buf = (const byte *)msg;

    if (remaining) {
        tries = 0;
        while (remaining) {
            int wrote = (int)FS_FileWrite(buf, 1, remaining, f);
            if (!wrote) {
                if (tries) {
                    return;
                }
                tries = 1;
            }
            if (wrote == -1) {
                return;
            }
            buf += wrote;
            remaining -= wrote;
        }
    }

    if (fsh[h].handleSync) {
        fflush(f);
    }
}

static int FS_ListFilteredFilesDepth(const char *name, int *zpathLen)
{
    int depth;
    int len;
    int lastSep;

    depth = 0;
    len = 0;
    lastSep = 0;

    if (name[0]) {
        do {
            if (name[len] == '/' || name[len] == '\\') {
                ++depth;
                lastSep = len;
            }
            ++len;
        } while (name[len]);
    }

    if (zpathLen) {
        *zpathLen = lastSep;
    }

    if (len == lastSep + 1) {
        --depth;
    }

    return depth;
}

static int FS_ListFilteredFilesPathDepth(const char *path)
{
    int pathDepth;

    pathDepth = FS_ListFilteredFilesDepth(path, NULL);
    if (path[0]) {
        ++pathDepth;
    }

    return pathDepth;
}

static void FS_ListFilteredFilesAdd(const char *name, const char **list, int *nfiles)
{
    int i;

    if (*nfiles == 0xfff) {
        return;
    }

    for (i = 0; i < *nfiles; ++i) {
        if (!I_stricmp(name, list[i])) {
            return;
        }
    }

    list[*nfiles] = CopyStringInternal(name);
    ++*nfiles;
}

static void FS_ListFilteredFilesAddOrCap(const char *name, const char **list, int *nfiles)
{
    if (*nfiles == 0xfff) {
        *nfiles = 0xfff;
        return;
    }

    FS_ListFilteredFilesAdd(name, list, nfiles);
}

static void FS_ListFilteredIwdFile(const char *name, const char *sanitizedPath, int pathLength, int pathDepth, const char *extension, int extensionLen, qboolean isDirSearch, const char *filter, const char **list, int *nfiles)
{
    char trimmedName[256];
    int zpathLen;
    int depth;
    int nameLen;
    int start;

    if (filter) {
        if (Com_FilterPath(filter, name, 0)) {
            FS_ListFilteredFilesAddOrCap(name, list, nfiles);
        }
        return;
    }

    depth = FS_ListFilteredFilesDepth(name, &zpathLen);
    if (depth != pathDepth) {
        return;
    }

    if (pathLength > zpathLen) {
        return;
    }

    if (pathLength > 0 && name[pathLength] != '/') {
        return;
    }

    if (I_strnicmp(name, sanitizedPath, pathLength)) {
        return;
    }

    nameLen = (int)strlen(name);

    if (isDirSearch) {
        if (nameLen <= 0 || name[nameLen - 1] != '/') {
            return;
        }
    } else if (extensionLen) {
        if (extensionLen >= nameLen) {
            return;
        }
        if (name[nameLen - extensionLen - 1] != '.') {
            return;
        }
        if (I_stricmp(name + nameLen - extensionLen, extension)) {
            return;
        }
    }

    start = pathLength ? pathLength + 1 : 0;

    if (isDirSearch) {
        strcpy(trimmedName, name + start);
        nameLen = (int)strlen(trimmedName);
        if (nameLen > 0) {
            trimmedName[nameLen - 1] = '\0';
        }
        FS_ListFilteredFilesAddOrCap(trimmedName, list, nfiles);
    } else {
        FS_ListFilteredFilesAddOrCap(name + start, list, nfiles);
    }
}

const char **FS_ListFilteredFiles(searchpath_t *searchPath, const char *path, const char *extension, const char *filter, FsListBehavior behavior, int *numfiles, int allocTrackType)
{
    char sanitizedPath[256];
    char ospath[COD2_OSPATH];
    const char *list[4096];
    searchpath_t *search;
    int pathLength;
    int pathDepth;
    int extensionLen;
    qboolean isDirSearch;
    int nfiles;
    const char **filelist;
    int i;

    (void)allocTrackType;

    if (!path) {
        *numfiles = 0;
        return NULL;
    }

    if (!extension) {
        extension = "";
    }

    if (!FS_SanitizeFilename(path, sanitizedPath, sizeof(sanitizedPath))) {
        *numfiles = 0;
        return NULL;
    }

    isDirSearch = !I_stricmp(extension, "/");

    pathLength = (int)strlen(sanitizedPath);
    if (pathLength > 0 && (sanitizedPath[pathLength - 1] == '\\' || sanitizedPath[pathLength - 1] == '/')) {
        --pathLength;
    }

    extensionLen = (int)strlen(extension);
    pathDepth = FS_ListFilteredFilesPathDepth(sanitizedPath);

    nfiles = 0;
    for (search = searchPath; search; search = (searchpath_t *)(uintptr_t)search->next) {
        if (!FS_UseSearchPath(search)) {
            continue;
        }

        if (search->pack) {
            pack_t *pack;
            fileInPack_t *buildBuffer;

            pack = search->pack;
#if defined(COD2_CODX_147) && COD2_CODX_147
            if (search->language != COD2X_ASSET_LANGUAGE && !search->bLocalized && fs_numServerIwds > 0) {
#else
            if (!search->bLocalized && fs_numServerIwds > 0) {
#endif
                qboolean pure;

                pure = 0;
                for (i = 0; i < fs_numServerIwds; ++i) {

                    if (fs_serverIwds[i] == pack->checksum) {
                        pure = 1;
                        break;
                    }
                }
                if (!pure) {
                    continue;
                }
            }

            buildBuffer = pack->buildBuffer;
            for (i = 0; i < pack->numfiles; ++i) {
                FS_ListFilteredIwdFile(buildBuffer[i].name, sanitizedPath, pathLength, pathDepth, extension, extensionLen, isDirSearch, filter, list, &nfiles);
            }
        } else if (search->dir) {
            char **sysFiles;
            int numSysFiles;

            if ((fs_restrict->current.enabled || fs_numServerIwds) && behavior == FS_LIST_PURE_ONLY) {
                continue;
            }

            FS_BuildOSPath_Internal(search->dir->path, search->dir->gamedir, sanitizedPath, ospath, sizeof(ospath), 0);
            sysFiles = Sys_ListFiles(ospath, extension, filter, &numSysFiles, isDirSearch);

            for (i = 0; i < numSysFiles; ++i) {
                FS_ListFilteredFilesAddOrCap(sysFiles[i], list, &nfiles);
            }

            Sys_FreeFileList(sysFiles);
        }
    }

    *numfiles = nfiles;
    if (!nfiles) {
        return NULL;
    }

    filelist = (const char **)Z_MallocInternal((nfiles + 1) * sizeof(*filelist));
    for (i = 0; i < nfiles; ++i) {
        filelist[i] = list[i];
    }
    filelist[nfiles] = NULL;

    return filelist;
}

const char **FS_ListFiles(const char *path, const char *extension, FsListBehavior behavior, int *numfiles, int allocTrackType)
{
    return FS_ListFilteredFiles(fs_searchpaths, path, extension, NULL, behavior, numfiles, allocTrackType);
}

int FS_GetFileList(const char *path, const char *extension, FsListBehavior behavior, char *listbuf, int bufsize)
{
    int fileCount;
    int i;
    int nTotal;
    const char **fileNames;

    listbuf[0] = '\0';
    fileCount = 0;

    if (!I_stricmp(path, "$modlist")) {
        return FS_GetModList(listbuf, bufsize);
    }

    fileNames = FS_ListFilteredFiles(fs_searchpaths, path, extension, NULL, behavior, &fileCount, 3);
    nTotal = 0;

    for (i = 0; i < fileCount; i++) {
        int len = (int)strlen(fileNames[i]) + 1;
        nTotal += len;
        if (nTotal + 1 >= bufsize) {
            fileCount = i;
            break;
        }
        strcpy(listbuf, fileNames[i]);
        listbuf += len;
    }

    if (fileNames) {
        const char **p;
        for (p = fileNames; *p; p++) {
            Z_FreeInternal((void *)*p);
        }
        Z_FreeInternal((void *)fileNames);
    }
    return fileCount;
}

static int FS_IwdLanguageChar(int c)
{
    return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z');
}

static const char *FS_ExtractIwdLanguageName(const char *iwdName)
{
    int slot = iString ^ 1;
    int i;

    iString = slot;
    if (strlen(iwdName) <= 9) {
        szIwdLanguageName[slot][0] = '\0';
        return szIwdLanguageName[slot];
    }

    memset(szIwdLanguageName[slot], 0, sizeof(szIwdLanguageName[slot]));
    for (i = 0; i < 54 && iwdName[i + 10] && FS_IwdLanguageChar((unsigned char)iwdName[i + 10]); ++i) {
        szIwdLanguageName[slot][i] = iwdName[i + 10];
    }

    return szIwdLanguageName[slot];
}

static int FS_SortFileCompare(const char *s1, const char *s2)
{
    int c1;
    int c2;

    do {
        c1 = (signed char)*s1++;
        c2 = (signed char)*s2++;

        if (I_islower(c1))
            c1 -= 0x20;
        if (I_islower(c2))
            c2 -= 0x20;

        if (c1 == '\\' || c1 == ':')
            c1 = '/';
        if (c2 == '\\' || c2 == ':')
            c2 = '/';

        if (c1 < c2)
            return -1;
        if (c1 > c2)
            return 1;
    } while (c1);

    return 0;
}

void FS_SortFileList(const char **filelist, int numfiles)
{
    const char **sortedlist;
    int numsortedfiles;

    sortedlist = (const char **)Z_MallocInternal((numfiles + 1) * sizeof(*sortedlist));
    sortedlist[0] = NULL;

    for (numsortedfiles = 0; numsortedfiles < numfiles; numsortedfiles++) {
        const char *s1 = filelist[numsortedfiles];
        int j;

        for (j = 0; j < numsortedfiles; j++) {
            if (FS_SortFileCompare(s1, sortedlist[j]) < 0) {
                break;
            }
        }

        if (j < numsortedfiles) {
            int k;
            for (k = numsortedfiles; k > j; k--) {
                sortedlist[k] = sortedlist[k - 1];
            }
        }
        sortedlist[j] = s1;
    }

    Com_Memcpy(filelist, sortedlist, numfiles * sizeof(*filelist));
    Z_FreeInternal(sortedlist);
}

fileHandle_t FS_OpenFileOverwrite(const char *qpath)
{
    char ospath[COD2_OSPATH];
    DWORD attrs;
    DWORD writableAttrs;
    FILE *fp;
    fileHandle_t f;
    fileHandleData_t *entry;

    if (FS_GetFileOsPath(qpath, ospath, sizeof(ospath)) < 0) {
        Com_Error(1, "FS_FOpenFileOverWrite: Failed to open %s for writing.  It either does not exist or is in a iwd file.", qpath);
        return 0;
    }

    if (fs_debug->current.integer) {
        Com_Printf("FS_FOpenFileOverWrite: %s\n", ospath);
    }

#if COD2_WINDOWS_NATIVE
    if (!Win_MakeWritable(ospath)) return 0;
#else
    attrs = GetFileAttributesA(ospath);
    writableAttrs = attrs & ~1u;
    if (writableAttrs != attrs) {
        SetFileAttributesA(ospath, writableAttrs);
    }
#endif

    fp = FS_FileOpen(ospath, "wb");
    if (!fp) {
        return 0;
    }

    for (f = 1; fsh[f].handleFiles.file.o; f++) {
        if (f == FS_NORMAL_HANDLES) {
            int i;
            for (i = 1; i < FS_TOTAL_HANDLES; i++) {
                Com_Printf((const char *)"FILE %2i: '%s'\n", i, fsh[i].name);
            }
            Com_Error(1, (const char *)"\x15"
                                       "FS_HandleForFile: none free");
            f = -1;
            break;
        }
    }
    entry = &fsh[f];
    entry->zipFile = NULL;
    entry->handleFiles.file.o = fp;
    I_strncpyz(entry->name, qpath, sizeof(entry->name));
    entry->handleSync = 0;

    return f;
}

static int iwdsort(const float *a, const float *b)
{
    const char *aa = *(const char *const *)a;
    const char *bb = *(const char *const *)b;

    if (!I_strncmp(aa, "          ", 10) && !I_strncmp(bb, "          ", 10)) {
        const char *pszLanguageA = FS_ExtractIwdLanguageName(aa);
        const char *pszLanguageB = FS_ExtractIwdLanguageName(bb);
        int aIsEnglish = !I_stricmp(pszLanguageA, "english");
        int bIsEnglish = !I_stricmp(pszLanguageB, "english");

        if (aIsEnglish && !bIsEnglish) {
            return -1;
        }
        if (!aIsEnglish && bIsEnglish) {
            return 1;
        }
    }

    return FS_SortFileCompare(aa, bb);
}

static void FS_AddSearchPathIwd(searchpath_t *search)
{
    searchpath_t **insert;

    if (!search->bLocalized) {
        search->next = (intptr_t)fs_searchpaths;
        fs_searchpaths = search;
        return;
    }

    insert = &fs_searchpaths;
    while (*insert && !(*insert)->bLocalized) {
        insert = (searchpath_t **)&(*insert)->next;
    }

    search->next = (intptr_t)*insert;
    *insert = search;
}

static void FS_PrintSupportedLanguagesOnce(void)
{
    int iSuppLang;

    if (bLanguagesListed) {
        return;
    }

    Com_Printf("Supported languages are:\n");
#if COD2_RECONCILED
    for (iSuppLang = 0; iSuppLang < 15; iSuppLang++) {
#else
    for (iSuppLang = 0; iSuppLang < 14; iSuppLang++) {
#endif
        Com_Printf("    %s\n", SEH_GetLanguageName(iSuppLang));
    }
    bLanguagesListed = 1;
}

static void FS_GetIwdLanguageName(const char *pszIwdFileName, char *outName)
{
    int len;
    const char *src;

    outName[0] = '\0';

    if (strlen(pszIwdFileName) <= 9) {
        return;
    }

    memset(outName, 0, 64);
    src = pszIwdFileName + 10;
    for (len = 0; src[len] && isalpha((unsigned char)src[len]) && len != 54; len++) {
        outName[len] = src[len];
    }
}

static pack_t *FS_LoadIwd(const char *iwdfile, const char *basename, const char *pszGameFolder)
{
    char filename_inzip[256];
    unz_file_info file_info;
    unz_global_info gi;
    unzFile uf;
    pack_t *iwd;
    fileInPack_t *buildBuffer;
    fileInPack_t *file;
    fileInPack_t **namePtr;
    int *fs_headerLongs;
    int fs_numHeaderLongs;
    int len;
    int hashSize;
    unsigned int i;

    uf = unzOpen(iwdfile);
    if (unzGetGlobalInfo(uf, &gi)) {
        return NULL;
    }

    fs_packFiles += gi.number_entry;
#if defined(COD2_CODX_147) && COD2_CODX_147 && !COD2_HOSTED
    extern void unzStartDirectory147(unzFile);
    unzStartDirectory147(uf);
#endif
    unzGoToFirstFile(uf);

    len = 0;
    for (i = 0; i < gi.number_entry; i++) {
#if COD2_RECONCILED
        if (unzGetCurrentFileInfo(uf, &file_info, filename_inzip, sizeof(filename_inzip), 0, 0, 0, 0)) {
            break;
        }
        len += strlen(filename_inzip) + 1;
#else
        if (!unzGetCurrentFileInfo(uf, &file_info, filename_inzip, sizeof(filename_inzip), 0, 0, 0, 0)) {
            len += strlen(filename_inzip) + 1;
        }
#endif
        unzGoToNextFile(uf);
    }

    buildBuffer = (fileInPack_t *)Z_MallocInternal(gi.number_entry * sizeof(fileInPack_t) + len);
    namePtr = (fileInPack_t **)((char *)buildBuffer + gi.number_entry * sizeof(fileInPack_t));
    fs_headerLongs = (int *)Z_MallocInternal(gi.number_entry * sizeof(int));

    for (hashSize = 1, i = 11; i && hashSize <= (int)gi.number_entry; i--) {
        hashSize <<= 1;
    }

    iwd = (pack_t *)Z_MallocInternal(sizeof(pack_t) + hashSize * sizeof(fileInPack_t *));
    iwd->hashSize = hashSize;
    iwd->hashTable = (fileInPack_t **)((char *)iwd + sizeof(pack_t));
    for (i = 0; i < (unsigned int)iwd->hashSize; i++) {
        iwd->hashTable[i] = NULL;
    }

    I_strncpyz(iwd->iwdFilename, iwdfile, sizeof(iwd->iwdFilename));
    I_strncpyz(iwd->iwdBasename, basename, sizeof(iwd->iwdBasename));
    len = strlen(iwd->iwdBasename);
    if (len > 4 && !I_stricmp(iwd->iwdBasename + len - 4, ".iwd")) {
        iwd->iwdBasename[len - 4] = '\0';
    }

    iwd->handle = uf;
    iwd->numfiles = gi.number_entry;
    unzGoToFirstFile(uf);

    file = buildBuffer;
    fs_numHeaderLongs = 0;
    for (i = 0; i < gi.number_entry; i++, file++) {
        if (unzGetCurrentFileInfo(uf, &file_info, filename_inzip, sizeof(filename_inzip), 0, 0, 0, 0)) {
            break;
        }

        if (file_info.uncompressed_size) {
            fs_headerLongs[fs_numHeaderLongs++] = file_info.crc;
        }

        I_strlwr(filename_inzip);
        file->name = (char *)namePtr;
        strcpy((char *)namePtr, filename_inzip);
        namePtr = (fileInPack_t **)((char *)namePtr + strlen(filename_inzip) + 1);
        unzGetCurrentFileInfoPosition(uf, &file->pos);

        /* A file's length is an int, and callers add to it. An entry that
         * claims more than 1 GB is damaged and cannot be opened by name. */
        if (file_info.uncompressed_size <= 0x40000000) {
            hashSize = FS_HashFileName(filename_inzip, iwd->hashSize);
            file->next = (intptr_t)iwd->hashTable[hashSize];
            iwd->hashTable[hashSize] = file;
        }

        unzGoToNextFile(uf);
    }

    /* The list can break off early; the rest of the names were never read. */
    iwd->numfiles = i;

#if defined(COD2_CODX_147) && COD2_CODX_147 && !COD2_HOSTED
    extern void unzFinishDirectory147(unzFile);
    unzFinishDirectory147(uf);
#endif
#ifdef WEB_WASMFS
    unzWebFinishIndex(uf);
#endif
    iwd->checksum = Com_BlockChecksum(fs_headerLongs, fs_numHeaderLongs * sizeof(int));
    iwd->pure_checksum = Com_BlockChecksumKey(fs_headerLongs, fs_numHeaderLongs * sizeof(int), fs_checksumFeed);
    Z_FreeInternal(fs_headerLongs);
    iwd->buildBuffer = buildBuffer;
    strcpy(iwd->iwdGamename, pszGameFolder);
    return iwd;
}

/* A downloaded game archive against the one the game server lists under the
   remote name: 1 the same version, 0 another version or not an archive, -1 the
   server lists no such name. The checksum is FS_LoadIwd's. A web host can hold
   an older copy of a file; installed, it is still not the server's, so the next
   join downloads it again, without end. */
int FS_DownloadMatchesServer(const char *osPath, const char *remoteName)
{
    unz_global_info gi;
    unz_file_info file_info;
    unzFile uf;
    int *crcs;
    int count = 0;
    int listed = -1;
    int matches;
    size_t len = strlen(remoteName);
    unsigned int i;

    if (len <= 4 || I_stricmp(remoteName + len - 4, ".iwd"))
        return -1;
    for (i = 0; i < (unsigned int)fs_numServerReferencedIwds; i++) {
        const char *name = fs_serverReferencedIwdNames[i];
        if (name && strlen(name) == len - 4 && !I_strnicmp(name, remoteName, (int)(len - 4))) {
            listed = (int)i;
            break;
        }
    }
    if (listed < 0)
        return -1;

    uf = unzOpen(osPath);
    if (!uf)
        return 0;
    if (unzGetGlobalInfo(uf, &gi) || !gi.number_entry || gi.number_entry > 0x100000) {
        unzClose(uf);
        return 0;
    }
    crcs = (int *)Z_MallocInternal((int)(gi.number_entry * sizeof(int)));
    unzGoToFirstFile(uf);
    for (i = 0; i < gi.number_entry; i++) {
        if (unzGetCurrentFileInfo(uf, &file_info, NULL, 0, 0, 0, 0, 0))
            break;
        if (file_info.uncompressed_size)
            crcs[count++] = (int)file_info.crc;
        unzGoToNextFile(uf);
    }
    matches = i == gi.number_entry &&
              (int)Com_BlockChecksum(crcs, count * (int)sizeof(int)) == fs_serverReferencedIwds[listed];
    Z_FreeInternal(crcs);
    unzClose(uf);
    return matches;
}

#if COD2_RECONCILED && defined(COD2_CODX) && COD2_CODX && !defined(DEDICATED)
static int FS_NonPureReferencedIwd(const char *path, const char *folder, const char *file)
{
    char relative[256];
    int relativeLength = snprintf(relative, sizeof(relative), "%s/%s", folder, file);
    if (relativeLength < 0 || (size_t)relativeLength >= sizeof(relative) ||
        !NetHardening_ValidDownloadName(relative, 1))
        return 0;

    for (int i = 0; i < fs_numServerReferencedIwds; ++i) {
        const char *name = fs_serverReferencedIwdNames[i];
        char remote[256], renamed[256], osPath[COD2_OSPATH];
        if (!NetHardening_ValidDownloadName(name, 0))
            continue;
        int length = snprintf(remote, sizeof(remote), "%s.iwd", name);
        if (length < 0 || (size_t)length >= sizeof(remote) || !NetHardening_ReferencedIwd(remote, name))
            continue;
        length = snprintf(renamed, sizeof(renamed), "%s.%08x.iwd", name,
                          (unsigned int)fs_serverReferencedIwds[i]);
        if (FS_FilenameCompare(relative, remote) &&
            (length < 0 || (size_t)length >= sizeof(renamed) || FS_FilenameCompare(relative, renamed)))
            continue;

        FS_BuildOSPath_Internal(path, folder, file, osPath, sizeof(osPath), 0);
        return FS_DownloadMatchesServer(osPath, remote) == 1;
    }

    return 0;
}
#endif

static void FS_AddIwdFilesForGameDirectory(const char *path, const char *pszGameFolder)
{
    char iwdfile[COD2_OSPATH];
    char *sorted[1024];
    char **iwdfiles;
    char *pszIwdFileName;
    char *basename;
    int numfiles;
    int i;

    FS_BuildOSPath_Internal(path, pszGameFolder, "", iwdfile, sizeof(iwdfile), 0);
    if (!iwdfile[0])
        return;
    iwdfile[strlen(iwdfile) - 1] = '\0';

    iwdfiles = Sys_ListFiles(iwdfile, "iwd", NULL, &numfiles, 0);
#if COD2_RECONCILED && !(defined(COD2_CODX) && COD2_CODX)
    /* Both engines can share game data; the stock engine must not load the
       CoD2x menu and assets supplied by the other engine. Keep excluded names
       at the end so Sys_FreeFileList still owns every allocation. */
    {
        int kept = 0;
        for (i = 0; i < numfiles; ++i) {
            if (!I_strnicmp(iwdfiles[i], "iw_CoD2x_", 9))
                continue;
            char *excluded = iwdfiles[kept];
            iwdfiles[kept++] = iwdfiles[i];
            iwdfiles[i] = excluded;
        }
        numfiles = kept;
    }
#endif
#if defined(COD2_X64) && COD2_X64 && defined(COD2_CODX) && COD2_CODX
    /* A server loads every iwd but only one zPAM version of each kind. */
#ifdef DEDICATED
    if (numfiles > 0)
#else
    if (numfiles > 0 && Dvar_GetInt("dedicated") > 0)
#endif
        numfiles = SV_Cod2xZpamFilterIwds(iwdfile, iwdfiles, numfiles);
#endif

#if COD2_RECONCILED && defined(COD2_CODX) && COD2_CODX
    {
        Cod2xIwdSelection selection = {COD2X_REVISION, 1, 0, 0, 0,
            fs_gameDirVar->current.string, Cod2x_IwdNames()};
        int write = 0;
#ifndef DEDICATED
        /* A client run as a dedicated server loads like one. */
        selection.dedicated = Dvar_GetInt("dedicated") > 0;
        if (clc) {
            selection.connecting = clc->state >= CA_CONNECTING;
            selection.demo = clc->demoplaying;
            selection.listen = com_sv_running && com_sv_running->current.enabled &&
                               clc->state != CA_DISCONNECTED;
            selection.version = Cod2x_GameVersion();
        }
        /* Non-pure servers omit the loaded list but still name the archives they use.
           Require this connection's systeminfo because the old download references
           can survive a disconnect while a web transfer finishes. */
        int useReferenced = clc && clc->state >= CA_CONNECTED && !selection.dedicated &&
                            !selection.listen && !selection.demo && !cl_connectedToPureServer &&
                            !fs_numServerIwds && !selection.names[0] && CL_GetConfigString(1)[0];
#endif
#ifndef DEDICATED
        /* CoD2x src/shared/iwd.cpp logs each listing and every decision for fs_processedList. */
        if (numfiles > 0 && !selection.dedicated)
            Cod2x_IwdLogDirectory(iwdfile, fs_basepath->current.string, fs_gameDirVar->current.string,
                                  selection.connecting && !selection.listen ? selection.version : COD2X_REVISION,
                                  selection.names);
#endif
        for (i = 0; i < numfiles; ++i) {
            int reason = Cod2x_IwdAllowed(pszGameFolder, iwdfiles[i], (const char *const *)iwdfiles,
                                          numfiles, &selection);
#if COD2_HOSTED
#include "com_files/04.inc"
#endif
#ifndef DEDICATED
            if (!reason && useReferenced && FS_NonPureReferencedIwd(path, pszGameFolder, iwdfiles[i])) {
                reason = COD2X_IWD_REFERENCED;
                fs_connectionIwdMounted = 1;
            }
            if (!selection.dedicated)
                Cod2x_IwdLogFile(iwdfile, iwdfiles[i], reason);
#endif
            if (reason) {
                /* Keep every allocated name for Sys_FreeFileList, as upstream does. */
                char *excluded = iwdfiles[write];
                iwdfiles[write++] = iwdfiles[i];
                iwdfiles[i] = excluded;
            }
        }
        numfiles = write;
    }
#endif

    if (numfiles > 1024) {
        Com_Printf("WARNING: Exceeded max number of iwd files in %s/%s (%1/%1)\n", path, pszGameFolder, numfiles, 1024);
        numfiles = 1024;
    }

    for (i = 0; i < numfiles; i++) {
        sorted[i] = iwdfiles[i];
        if (!I_strncmp(sorted[i], "localized_", 10)) {
            memset(sorted[i], ' ', 10);
        }
    }

    qsort(sorted, numfiles, sizeof(sorted[0]), (int (*)(const void *, const void *))iwdsort);

    for (i = 0; i < numfiles; i++) {
        qboolean bIwdLocalized = 0;
        int iIwdLanguage = 0;
        pack_t *iwd;
        searchpath_t *search;

        pszIwdFileName = sorted[i];
#if defined(COD2_CODX_147) && COD2_CODX_147
        /* The shared language archive contains all translations. Restore
           its name before the ordinary language-specific path is chosen. */
        if (!I_strncmp(pszIwdFileName, "          ", 10) &&
            !I_stricmp(pszIwdFileName + 10, "CoD2x_01.iwd") && !I_stricmp(pszGameFolder, "main"))
            memcpy(pszIwdFileName, "localized_", 10);
#endif
        if (!I_strncmp(pszIwdFileName, "          ", 10)) {
            char *languageName;

            memcpy(pszIwdFileName, "localized_", 10);
            languageName = szIwdLanguageName[iString ^ 1];
            iString ^= 1;
            FS_GetIwdLanguageName(pszIwdFileName, languageName);

            if (!languageName[0]) {
                Com_Printf("WARNING: Localized assets iwd file %s/%s/%s has invalid name (no language specified). Proper naming convention is: localized_[language]_iwd#.iwd\n", path, pszGameFolder, pszIwdFileName);
                continue;
            }

            if (!SEH_GetLanguageIndexForName(languageName, &iIwdLanguage)) {
                Com_Printf("WARNING: Localized assets iwd file %s/%s/%s has invalid name (bad language name specified). Proper naming convention is: localized_[language]_iwd#.iwd\n", path, pszGameFolder, pszIwdFileName);
                FS_PrintSupportedLanguagesOnce();
                continue;
            }

            bIwdLocalized = 1;
        }

        FS_BuildOSPath_Internal(path, pszGameFolder, pszIwdFileName, iwdfile, sizeof(iwdfile), 0);
#if defined(COD2_CODX_147) && COD2_CODX_147
        if (!I_stricmp(pszGameFolder, "main") && Cod2x_AssetDigest(pszIwdFileName)) {
            char digest[65];
            if (FS_FilenameCompare(path, fs_homepath->current.string) ||
                !Cod2x_Sha256File(iwdfile, digest) ||
                !Cod2x_AssetMatches(pszGameFolder, pszIwdFileName, digest))
                continue;
            iIwdLanguage = COD2X_ASSET_LANGUAGE;
        }
#endif
        basename = pszIwdFileName;
        iwd = FS_LoadIwd(iwdfile, basename, pszGameFolder);
        if (!iwd) {
            continue;
        }

        search = (searchpath_t *)Z_MallocInternal(sizeof(searchpath_t));
        search->pack = iwd;
        search->dir = NULL;
        search->bLocalized = bIwdLocalized;
        search->language = iIwdLanguage;
        FS_AddSearchPathIwd(search);
    }

    Sys_FreeFileList(iwdfiles);
}

static void __attribute_regparm__(3)
    FS_AddGameDirectory(const char *path, const char *dir, qboolean bLanguageDirectory, int iLanguage)
{
    char szGameFolder[64];
    char ospath[COD2_OSPATH];
    searchpath_t *search;
    searchpath_t **insert;

    if (bLanguageDirectory) {
        Com_sprintf(szGameFolder, sizeof(szGameFolder), "%s/%s", dir, SEH_GetLanguageName(iLanguage));
    } else {
        I_strncpyz(szGameFolder, dir, sizeof(szGameFolder));
    }

    for (search = fs_searchpaths; search; search = *(searchpath_t **)&search->next) {
        if (!search->dir) {
            continue;
        }

        if (I_stricmp(search->dir->path, path)) {
            continue;
        }

        if (I_stricmp(search->dir->gamedir, szGameFolder)) {
            continue;
        }

        if (search->bLocalized != bLanguageDirectory) {
            Com_Printf("WARNING: game folder %s/%s added as both localized & non-localized. Using folder as %s\n", path, szGameFolder, search->bLocalized ? "localized" : "non-localized");
        }

        if (search->bLocalized && search->language != iLanguage) {
            Com_Printf("WARNING: game golder %s/%s re-added as localized folder with different language\n", path, szGameFolder);
        }
        return;
    }

    if (bLanguageDirectory) {
        FS_BuildOSPath_Internal(path, szGameFolder, "", ospath, sizeof(ospath), 0);
        if (!ospath[0])
            return;
        ospath[strlen(ospath) - 1] = '\0';
        if (!Sys_DirectoryHasContents(ospath)) {
            return;
        }
    } else {
        I_strncpyz(fs_gamedir, szGameFolder, sizeof(fs_gamedir));
    }

    search = (searchpath_t *)Z_MallocInternal(sizeof(*search));
    search->dir = (directory_t *)Z_MallocInternal(sizeof(*search->dir));
    I_strncpyz(search->dir->path, path, sizeof(search->dir->path));
    I_strncpyz(search->dir->gamedir, szGameFolder, sizeof(search->dir->gamedir));
    search->bLocalized = bLanguageDirectory;
    search->language = iLanguage;

    if (bLanguageDirectory && fs_searchpaths && !fs_searchpaths->bLocalized) {
        for (insert = &fs_searchpaths; *insert && !(*insert)->bLocalized; insert = (searchpath_t **)&(*insert)->next) {
            ;
        }
    } else {
        insert = &fs_searchpaths;
    }

    search->next = (intptr_t)*insert;
    *insert = search;

#if COD2_HOSTED
#include "com_files/02.inc"
#endif
    FS_AddIwdFilesForGameDirectory(path, szGameFolder);
}

void FS_CopyFile(char *fromOSPath, char *toOSPath)
{
    FILE *in;
    FILE *out;
    void *buffer;
    int len;

    in = FS_FileOpen(fromOSPath, "rb");
    if (!in) {
        return;
    }

    FS_FileSeek(in, 0, 2);
    len = ftell(in);
    FS_FileSeek(in, 0, 0);

    /* The position is -1 when it cannot be told, for a pipe say. */
    buffer = len >= 0 ? malloc(len) : NULL;
    if (len < 0 || (len && !buffer) || (int)FS_FileRead(buffer, 1, len, in) != len) {
        Com_Error(0, "\x15Short read in FS_CopyFile()\n");
    }
    FS_FileClose(in);

    if (!FS_CreatePath(toOSPath)) {
        out = FS_FileOpen(toOSPath, "wb");
        if (out) {
            if ((int)FS_FileWrite(buffer, 1, len, out) != len) {
                Com_Error(0, "\x15Short write in FS_CopyFile()\n");
            }
            FS_FileClose(out);
        }
    }

    free(buffer);
}

static __attribute_regparm__(3) int FS_FOpenFileRead_Internal(const char *filename, fileHandle_t *file, qboolean uniqueFILE, qboolean streamThread, qboolean fsOnly)
{
    char sanitizedName[256];
    char netpath[COD2_OSPATH];
    const char *extension;
    searchpath_t *search;
    pack_t *impureIwd;
    qboolean wasSkipped;

    if (!FS_SanitizeFilename(filename, sanitizedName, sizeof(sanitizedName))) {
        if (file) {
            *file = 0;
        }
        return -1;
    }

#if COD2_RECONCILED && defined(COD2_CODX) && COD2_CODX
    if (!strcmp(Cod2x_ConfigGame("", sanitizedName), "main"))
        fsOnly = 1;
#endif
    if (FS_IsSavedConfig(sanitizedName))
        fsOnly = 1;

    if (!file) {
        for (search = fs_searchpaths; search; search = (searchpath_t *)(uintptr_t)search->next) {
            if (!FS_UseSearchPath(search)) {
                continue;
            }

#if COD2_RECONCILED && defined(COD2_CODX) && COD2_CODX
            if (search->pack && !FS_IsSavedConfig(sanitizedName) && strcmp(Cod2x_ConfigGame("", sanitizedName), "main")) {
#else
            if (search->pack && !FS_IsSavedConfig(sanitizedName)) {
#endif
                pack_t *iwd = search->pack;
                fileInPack_t *iwdFile;
                long hash = FS_HashFileName(sanitizedName, iwd->hashSize);

                for (iwdFile = iwd->hashTable[hash]; iwdFile; iwdFile = (fileInPack_t *)(uintptr_t)iwdFile->next) {
                    if (!FS_FilenameCompare(iwdFile->name, sanitizedName)) {
                        return 1;
                    }
                }
            }

            if (search->dir) {
                FILE *handle;

                FS_BuildOSPath_Internal(search->dir->path, search->dir->gamedir, sanitizedName, netpath, sizeof(netpath), streamThread);
                handle = FS_FileOpen(netpath, "rb");
                if (handle) {
                    FS_FileClose(handle);
                    return 1;
                }
            }
        }

        return -1;
    }

    *file = FS_HandleForFile(streamThread);
    fsh[*file].handleFiles.unique = uniqueFILE;

    impureIwd = NULL;
    wasSkipped = 0;
    extension = Com_GetExtensionSubString(sanitizedName);

    for (search = fs_searchpaths; search; search = (searchpath_t *)(uintptr_t)search->next) {
        if (!FS_UseSearchPath(search)) {
            continue;
        }

        if (search->pack && !fsOnly) {
            pack_t *iwd = search->pack;
            fileInPack_t *iwdFile;
            long hash = FS_HashFileName(sanitizedName, iwd->hashSize);

            for (iwdFile = iwd->hashTable[hash]; iwdFile; iwdFile = (fileInPack_t *)(uintptr_t)iwdFile->next) {
                if (FS_FilenameCompare(iwdFile->name, sanitizedName)) {
                    continue;
                }

#if defined(COD2_CODX_147) && COD2_CODX_147
                if (search->language != COD2X_ASSET_LANGUAGE && !search->bLocalized && fs_numServerIwds) {
#else
                if (!search->bLocalized && fs_numServerIwds) {
#endif
                    int i;
                    qboolean pureMatch = 0;

                    for (i = 0; i < fs_numServerIwds; ++i) {
                        if (iwd->checksum == fs_serverIwds[i]) {
                            pureMatch = 1;
                            break;
                        }
                    }

                    if (!pureMatch) {
                        impureIwd = iwd;
                        goto next_searchpath;
                    }
                }

#if defined(COD2_CODX_147) && COD2_CODX_147
                if (search->language != COD2X_ASSET_LANGUAGE && !iwd->referenced) {
#else
                if (!iwd->referenced) {
#endif
                    static const char *const ignoredReferenceExts[] = {
                        ".hlsl", ".txt", ".cfg", ".levelshots", ".menu", ".arena", ".str", ""
                    };
                    const char *const *ext;
                    size_t nameLen = strlen(sanitizedName);
                    qboolean ignoredReference = 0;

                    for (ext = ignoredReferenceExts; (*ext)[0]; ++ext) {
                        size_t extLen = strlen(*ext);
                        if (nameLen >= extLen && !I_stricmp(sanitizedName + nameLen - extLen, *ext)) {
                            ignoredReference = 1;
                            break;
                        }
                    }

                    if (!ignoredReference) {
                        iwd->referenced = 1;
                    }
                }

                if (uniqueFILE) {
                    fsh[*file].handleFiles.file.z = unzReOpen(iwd->iwdFilename, iwd->handle);
                    if (!fsh[*file].handleFiles.file.z) {
                        if (streamThread) {
                            FS_FCloseFile(*file);
                            *file = 0;
                            return -1;
                        }
                        Com_Error(0, "\x15"
                                     "Couldn't reopen %s",
                                  iwd->iwdFilename);
                    }
                } else {
                    fsh[*file].handleFiles.file.z = iwd->handle;
                }

                I_strncpyz(fsh[*file].name, sanitizedName, sizeof(fsh[*file].name));
                fsh[*file].zipFile = iwd;
                fsh[*file].zipFilePos = (int)iwdFile->pos;
                unzSetCurrentFileInfoPosition(fsh[*file].handleFiles.file.z, iwdFile->pos);
                unzOpenCurrentFile(fsh[*file].handleFiles.file.z);

                if (fs_debug->current.integer && !streamThread) {
                    Com_Printf("FS_FOpenFileRead: %s (found in '%s')\n", sanitizedName, iwd->iwdFilename);
                }

                return FS_filelength(*file);
            }
        }

        if (search->dir) {
            FILE *handle;

            if (fs_restrict->current.enabled || fs_numServerIwds) {
                if (!search->bLocalized && !FS_PureIgnoresExtension(extension)) {
                    if (wasSkipped) {
                        continue;
                    }

                    FS_BuildOSPath_Internal(search->dir->path, search->dir->gamedir, sanitizedName, netpath, sizeof(netpath), streamThread);
                    handle = FS_FileOpen(netpath, "rb");
                    if (!handle) {
                        continue;
                    }
                    FS_FileClose(handle);
                    wasSkipped = 1;
                    continue;
                }
            }

            FS_BuildOSPath_Internal(search->dir->path, search->dir->gamedir, sanitizedName, netpath, sizeof(netpath), streamThread);
            handle = FS_FileOpen(netpath, "rb");
            fsh[*file].handleFiles.file.o = handle;
            if (!handle) {
                continue;
            }

            if (!search->bLocalized && !FS_PureIgnoresExtension(extension)) {
#if COD2_RECONCILED
                fs_fakeChkSum = Com_CrtRand() + 1;
#else
                fs_fakeChkSum = rand() + 1;
#endif
            }

            I_strncpyz(fsh[*file].name, sanitizedName, sizeof(fsh[*file].name));
            fsh[*file].zipFile = NULL;

            if (fs_debug->current.integer && !streamThread) {
                Com_Printf("FS_FOpenFileRead: %s (found in '%s/%s')\n", sanitizedName, search->dir->path, search->dir->gamedir);
            }

            if (fs_copyfiles->current.enabled && !I_stricmp(search->dir->path, fs_cdpath->current.string)) {
                char copyPath[COD2_OSPATH];

                FS_BuildOSPath_Internal(fs_basepath->current.string, search->dir->gamedir, sanitizedName, copyPath, sizeof(copyPath), streamThread);
                FS_CopyFile(netpath, copyPath);
            }

            return FS_filelength(*file);
        }

    next_searchpath:;
    }

    if (fs_debug->current.integer && !streamThread) {
        Com_Printf("Can't find %s\n", filename);
    }

    *file = 0;

    if (impureIwd) {
        Com_Error(1, "EXE_UNPURECLIENTDETECTED\x15\n%s", impureIwd->iwdFilename);
    }

    if (wasSkipped) {
        return -2;
    }

    return -1;
}

int FS_FOpenFileRead(const char *filename, fileHandle_t *file, qboolean uniqueFILE)
{
    com_fileAccessed = 1;

#if !COD2_RECONCILED
    if (__builtin_expect(FS_PureIgnoresExtension(Com_GetExtensionSubString(filename)) != 0, 0)) {
        int len = FS_FOpenFileRead_Internal(filename, file, uniqueFILE, 0, 1);
        if ((unsigned int)(len + 2) > 1) {
            return len;
        }
    }

#endif
    if (filename && filename[0] == '$') {
        char fontPath[256];
        const char *base = (I_stricmp(filename, "$font") == 0) ? "normalFont" : filename + 1;
        Com_sprintf(fontPath, sizeof(fontPath), "fonts/%s", base);
        return FS_FOpenFileRead_Internal(fontPath, file, uniqueFILE, 0, 0);
    }

    return FS_FOpenFileRead_Internal(filename, file, uniqueFILE, 0, 0);
}

int FS_FOpenFileReadStream(const char *filename, fileHandle_t *file, qboolean uniqueFILE)
{
    return FS_FOpenFileRead_Internal(filename, file, uniqueFILE, 1, 0);
}

qboolean FS_TouchFile(const char *name)
{
    fileHandle_t f;

    com_fileAccessed = 1;

#if !COD2_RECONCILED
    if (FS_PureIgnoresExtension(Com_GetExtensionSubString(name)) != 0) {
        int len = FS_FOpenFileRead_Internal(name, &f, 0, 0, 1);
        if ((unsigned int)(len + 2) > 1) {
            goto opened;
        }
    }

#endif
    FS_FOpenFileRead_Internal(name, &f, 0, 0, 0);

#if !COD2_RECONCILED
opened:
#endif
    if (f) {
        FS_FCloseFile(f);
        return 1;
    }

    return 0;
}

int FS_ReadFile(const char *qpath, void **buffer)
{
    fileHandle_t h;
    int len;

    if (!qpath || !qpath[0]) {
        Com_Error(0, "\x15"
                     "FS_ReadFile with empty name\n");
    }

    com_fileAccessed = 1;
#if !COD2_RECONCILED
    if (FS_PureIgnoresExtension(Com_GetExtensionSubString(qpath))) {
        len = FS_FOpenFileRead_Internal(qpath, &h, 0, 0, 1);
        if ((unsigned int)(len + 2) <= 1) {
            len = FS_FOpenFileRead_Internal(qpath, &h, 0, 0, 0);
        }
    } else
#endif
    {
        len = FS_FOpenFileRead_Internal(qpath, &h, 0, 0, 0);
    }

    if (!h) {
        if (buffer) {
            *buffer = NULL;
        }
        return -1;
    }

    if (buffer) {
        byte *buf;

        ++fs_loadStack;
        buf = (byte *)Hunk_AllocateTempMemoryInternal(len + 1);
        *buffer = buf;
        FS_Read(buf, len, h);
        buf[len] = '\0';
    }

    FS_FCloseFile(h);
    return len;
}

fileHandle_t FS_FOpenFileWrite(const char *filename)
{
    char ospath[COD2_OSPATH];
    FILE *fp;
    fileHandle_t f;
    fileHandleData_t *entry;

    FS_BuildOSPath_Internal(fs_homepath->current.string, fs_gamedir, filename, ospath, sizeof(ospath), 0);

    if (fs_debug->current.integer) {
        Com_Printf("FS_FOpenFileWrite: %s\n", ospath);
    }

    if (FS_CreatePath(ospath)) {
        return 0;
    }

    fp = FS_FileOpen(ospath, "wb");
    if (!fp) {
        return 0;
    }

    f = FS_HandleForFile(0);
    entry = &fsh[f];
    entry->zipFile = NULL;
    entry->handleFiles.file.o = fp;
    I_strncpyz(entry->name, filename, sizeof(entry->name));
    entry->handleSync = 0;

    return f;
}

#if COD2_HOSTED
#include "com_files/03.inc"
#endif

#if defined(COD2_CODX_147) && COD2_CODX_147
/* Only the local recordings list supplies this path. A virtual path can
   select another file when two mods have recordings with the same name. */
fileHandle_t FS_OpenMenuRecording(const char *path)
{
    size_t len = strlen(path);
    if (len <= 5 || I_stricmp(path+len-5, ".dm_1"))
        return 0;
    FILE *stream = FS_FileOpen(path, "rb");
    if (!stream)
        return 0;
    fileHandle_t file = FS_HandleForFile(0);
    fileHandleData_t *entry = &fsh[file];
    entry->zipFile = NULL;
    entry->handleFiles.file.o = stream;
    entry->handleFiles.unique = 1;
    entry->handleSync = 0;
    I_strncpyz(entry->name, path, sizeof(entry->name));
    return file;
}

#endif
qboolean FS_WriteFile(const char *qpath, const void *buffer, int size)
{
    fileHandle_t h;
    int actualSize;

    h = FS_FOpenFileWrite(qpath);
    if (!h) {
        Com_Printf("Failed to open %s\n", qpath);
        return 0;
    }

    {
        fileHandleData_t *entry = &fsh[h];
        FILE *f = entry->handleFiles.file.o;
        const byte *buf = (const byte *)buffer;
        int remaining;
        int tries;

        actualSize = size;
        if (size) {
            remaining = size;
            tries = 0;
            while (remaining) {
                int wrote = (int)FS_FileWrite(buf, 1, remaining, f);
                if (!wrote) {
                    if (tries) {
                        actualSize = 0;
                        break;
                    }
                    tries = 1;
                    continue;
                }
                if (wrote == -1) {
                    actualSize = 0;
                    break;
                }
                buf += wrote;
                remaining -= wrote;
            }
        }

        if (entry->handleSync) {
            fflush(f);
        }
    }

    FS_FCloseFile(h);

    if (actualSize != size) {
        if (qpath[0]) {
            char ospath[COD2_OSPATH];

            FS_BuildOSPath_Internal(fs_homepath->current.string, fs_gamedir, qpath, ospath, sizeof(ospath), 0);
            FS_Remove(ospath);
        }
        return 0;
    }

    return 1;
}

fileHandle_t FS_FOpenTextFileWrite(const char *filename)
{
    char ospath[COD2_OSPATH];
    FILE *fp;
    fileHandle_t f;
    fileHandleData_t *entry;

    for (f = 1; fsh[f].handleFiles.file.o; f++) {
        if (f == FS_NORMAL_HANDLES) {
            int i;
            for (i = 1; i < FS_TOTAL_HANDLES; i++) {
                Com_Printf((const char *)"FILE %2i: '%s'\n", i, fsh[i].name);
            }
            Com_Error(1, (const char *)"\x15"
                                       "FS_HandleForFile: none free");
            f = -1;
            break;
        }
    }
    entry = &fsh[f];
    entry->zipFile = NULL;

    FS_BuildOSPath_Internal(fs_homepath->current.string, fs_gamedir, filename, ospath, sizeof(ospath), 0);

    if (fs_debug->current.integer) {
        Com_Printf("FS_FOpenFileWrite: %s\n", ospath);
    }

    if (FS_CreatePath(ospath)) {
        return 0;
    }

    fp = FS_FileOpen(ospath, "wt");
    entry->handleFiles.file.o = fp;
    I_strncpyz(entry->name, filename, sizeof(entry->name));
    entry->handleSync = 0;

    if (!fp) {
        return 0;
    }

    return f;
}

fileHandle_t FS_FOpenFileAppend(const char *filename)
{
    char ospath[COD2_OSPATH];
    FILE *fp;
    fileHandle_t f;
    fileHandleData_t *entry;

    for (f = 1; fsh[f].handleFiles.file.o; f++) {
        if (f == FS_NORMAL_HANDLES) {
            int i;
            for (i = 1; i < FS_TOTAL_HANDLES; i++) {
                Com_Printf((const char *)"FILE %2i: '%s'\n", i, fsh[i].name);
            }
            Com_Error(1, (const char *)"\x15"
                                       "FS_HandleForFile: none free");
            f = -1;
            break;
        }
    }
    entry = &fsh[f];
    entry->zipFile = NULL;
    I_strncpyz(entry->name, filename, sizeof(entry->name));

    FS_BuildOSPath_Internal(fs_homepath->current.string, fs_gamedir, filename, ospath, sizeof(ospath), 0);

    if (fs_debug->current.integer) {
        Com_Printf("FS_FOpenFileAppend: %s\n", ospath);
    }

    if (FS_CreatePath(ospath)) {
        return 0;
    }

    fp = FS_FileOpen(ospath, "at");
    entry->handleFiles.file.o = fp;
    entry->handleSync = 0;

    if (!fp) {
        return 0;
    }

    return f;
}

int FS_FOpenFileByMode(const char *qpath, fileHandle_t *f, fsMode_t mode)
{
    int len;
    qboolean sync;

    switch (mode) {
    case FS_READ:
        com_fileAccessed = 1;
#if !COD2_RECONCILED
        if (FS_PureIgnoresExtension(Com_GetExtensionSubString(qpath))) {
            len = FS_FOpenFileRead_Internal(qpath, f, 1, 0, 1);
            if ((unsigned int)(len + 2) > 1) {
                sync = 0;
                break;
            }
        }
#endif
        len = FS_FOpenFileRead_Internal(qpath, f, 1, 0, 0);
        sync = 0;
        break;

    case FS_WRITE:
        *f = FS_FOpenFileWrite(qpath);
        len = *f ? 0 : -1;
        sync = 0;
        break;

    case FS_APPEND:
        sync = 0;
        *f = FS_FOpenFileAppend(qpath);
        len = (*f < 1) ? -1 : 0;
        break;

    case FS_APPEND_SYNC:
        sync = 1;
        *f = FS_FOpenFileAppend(qpath);
        len = (*f < 1) ? -1 : 0;
        break;

    default:
        Com_Error(0, "\x15"
                     "FSH_FOpenFile: bad mode");
        len = 6969;
        sync = 0;
        break;
    }

#if defined(COD2_X64)
    if (f) {
        fileHandleData_t *entry = &fsh[*f];
        if (*f) {
            entry->fileSize = len;
            entry->streamed = 0;
        }
        entry->handleSync = sync;
    }
#else
    if (f && *f) {
        fileHandleData_t *entry = &fsh[*f];
        entry->fileSize = len;
        entry->streamed = 0;
        entry->handleSync = sync;
    }
#endif

    return len;
}

static void FS_AddGameDirectoryAllLanguages(const char *path, const char *dir)
{
    int i;

    for (i = 14; i >= 0; --i) {
        FS_AddGameDirectory(path, dir, 1, i);
    }
    FS_AddGameDirectory(path, dir, 0, 0);
}

static void FS_AddRawGameDirectories(const char *path)
{
    FS_AddGameDirectoryAllLanguages(path, "devraw_shared");
    FS_AddGameDirectoryAllLanguages(path, "devraw");
    FS_AddGameDirectoryAllLanguages(path, "raw_shared");
    FS_AddGameDirectoryAllLanguages(path, "raw");
}

void FS_Startup(const char *gameName)
{
    const char *path;
    const char *dir;

#if COD2_RECONCILED && defined(COD2_CODX) && COD2_CODX && !defined(DEDICATED)
    fs_connectionIwdMounted = 0;
#endif
    Com_Printf("----- FS_Startup -----\n");
    FS_RegisterDvars();

#if defined(COD2_CODX_147) && COD2_CODX_147
    /* Preserve shared configs while keeping the original game data read-only. */
    static int explainedHome;
    if (!explainedHome && Dvar_GetInt("fs_cod2xInstallPath") == 1) {
        explainedHome = 1;
        Com_Printf("fs_cod2xInstallPath 1: CoD2x files go in your user folder. The game folder stays read-only.\n");
    }
#endif
    if (fs_useOldAssets->current.enabled) {
        path = fs_basepath->current.string;
        if (*path) {
            FS_AddGameDirectoryAllLanguages(path, "tempcod");
        }

        path = fs_homepath->current.string;
        if (*path) {
            FS_AddGameDirectoryAllLanguages(path, "tempcod");
        }
    }

    path = fs_basepath->current.string;
    if (*path) {
        FS_AddRawGameDirectories(path);
    }

    path = fs_homepath->current.string;
    if (*path) {
        FS_AddRawGameDirectories(path);
    }

    path = fs_cdpath->current.string;
    if (*path) {
        FS_AddRawGameDirectories(path);
        FS_AddGameDirectoryAllLanguages(path, gameName);
    }

    path = fs_basepath->current.string;
    if (*path) {
        FS_AddGameDirectoryAllLanguages(path, gameName);
    }

#if COD2_RECONCILED
    path = fs_basepath->current.string;
    if (*path && I_stricmp(fs_homepath->current.string, path)) {
        FS_AddGameDirectoryAllLanguages(fs_homepath->current.string, gameName);
    }
#else
#if (COD2_APPLE_SDK && defined(DEDICATED)) || (defined(COD2_X64) && COD2_X64 && defined(COD2_CODX) && COD2_CODX)
    path = fs_homepath->current.string;
    if (*path && I_stricmp(path, fs_basepath->current.string))
        FS_AddGameDirectoryAllLanguages(path, gameName);
#endif
#endif

    dir = fs_basegame->current.string;
    if (*dir && !I_stricmp(gameName, "main") && I_stricmp(dir, gameName)) {
        path = fs_cdpath->current.string;
        if (*path) {
            FS_AddGameDirectoryAllLanguages(path, dir);
        }

        path = fs_basepath->current.string;
        if (*path) {
            FS_AddGameDirectoryAllLanguages(path, dir);
        }

        path = fs_homepath->current.string;
        if (*path && I_stricmp(path, fs_basepath->current.string)) {
            FS_AddGameDirectoryAllLanguages(path, dir);
        }
    }

    dir = fs_gameDirVar->current.string;
    if (*dir && !I_stricmp(gameName, "main") && I_stricmp(dir, gameName)) {
        path = fs_cdpath->current.string;
        if (*path) {
            FS_AddGameDirectoryAllLanguages(path, dir);
        }

        path = fs_basepath->current.string;
        if (*path) {
            FS_AddGameDirectoryAllLanguages(path, dir);
        }

        path = fs_homepath->current.string;
        if (*path && I_stricmp(path, fs_basepath->current.string)) {
            FS_AddGameDirectoryAllLanguages(path, dir);
        }
    }

#if COD2_WINDOWS_NATIVE || !COD2_APPLE_SDK || !defined(DEDICATED)
    Com_ReadCDKey();
#endif
    FS_AddCommands();
#if COD2_RECONCILED && defined(COD2_CODX) && COD2_CODX && !defined(DEDICATED)
    if (clc && clc->demoplaying) {
        FS_AddGameDirectoryAllLanguages(fs_basepath->current.string, "movie");
#if COD2_HOSTED
        /* Browser-installed movie packs live beside the player's persistent main folder. */
        path = fs_homepath->current.string;
        if (*path && I_stricmp(path, fs_basepath->current.string))
            FS_AddGameDirectoryAllLanguages(path, "movie");
#endif
        I_strncpyz(fs_gamedir, fs_gameDirVar->current.string[0] ? fs_gameDirVar->current.string : "main", sizeof(fs_gamedir));
    }
    Cod2x_IwdDirty(1);
#endif
#if COD2_HOSTED
    DL_ArchivesChanged(1);
#endif
    fs_iwdArrived = 0;
    FS_DisplayPath(1);
    Dvar_ClearModified(fs_gameDirVar);
    Com_Printf("----------------------\n");
    Com_Printf("%d files in iwd files\n", fs_packFiles);
}

void FS_Restart(int checksumFeed)
{
    searchpath_t *search;

    FS_Shutdown(0);
    fs_checksumFeed = checksumFeed;

    for (search = fs_searchpaths; search; search = *(searchpath_t **)&search->next) {
        if (search->pack) {
            search->pack->referenced = 0;
        }
    }

    FS_Startup("main");
    SEH_Init_StringEd();
    SEH_UpdateLanguageInfo();
    FS_SetRestrictions();

#if COD2_RECONCILED
    if (FS_ReadFile(fs_defaultConfigName, NULL) <= 0) {
#else
    if (FS_ReadFile("default_mp.cfg", NULL) <= 0) {
#endif
        if (lastValidBase[0]) {
            FS_PureServerSetLoadedIwds("", "");
            Dvar_SetString(fs_basepath, lastValidBase);
            Dvar_SetString(fs_gameDirVar, lastValidGame);
            lastValidBase[0] = 0;
            lastValidGame[0] = 0;
            Dvar_SetBool(fs_restrict, 0);
            FS_Restart(checksumFeed);
            Com_Error(1, "Invalid game folder\n");
        }

#if COD2_RECONCILED
        Com_Error(0, "Couldn't load %s.  Make sure Call of Duty is run from the correct folder.", fs_defaultConfigName);
#else
        Com_Error(0, "Couldn't load %s.  Make sure Call of Duty is run from the correct folder.", "default_mp.cfg");
#endif
    }

    /* A new game folder leaves the settings as they are. The original ran
       config_mp.cfg by its bare name here, so a file of that name in the mod's
       folder, in main/ or in any archive replaced the player's settings, and the
       game then saved them. The player's own file holds what is already set. */

    I_strncpyz(lastValidBase, fs_basepath->current.string, sizeof(lastValidBase));
    I_strncpyz(lastValidGame, fs_gameDirVar->current.string, sizeof(lastValidGame));
}

void FS_IwdArrived(void)
{
    fs_iwdArrived = 1;
}

qboolean FS_ConditionalRestart(int checksumFeed)
{
    const dvar_t *sv_running = com_sv_running;

    if (sv_running->current.enabled)
        return 0;

    /* A download installed a file since the last start: the next join must see
       it. The original restarted only for a new game folder or checksum feed,
       so after one file arrived and the next failed, the join asked for the
       first one again. */
    if (fs_iwdArrived) {
        FS_Restart(checksumFeed);
        return 1;
    }

#if COD2_RECONCILED && defined(COD2_CODX) && COD2_CODX
    if (Cod2x_IwdDirty(0)) {
        FS_Restart(checksumFeed);
        return 1;
    }
#endif

#if COD2_HOSTED
    if (DL_ArchivesChanged(0)) {
        FS_Restart(checksumFeed);
        return 1;
    }
#endif
    if (fs_gameDirVar->modified || fs_checksumFeed != checksumFeed) {
        FS_Restart(checksumFeed);
        return 1;
    }

    return 0;
}

void FS_InitFilesystem(void)
{
    Com_StartupVariable("fs_cdpath");
    Com_StartupVariable("fs_basepath");
    Com_StartupVariable("fs_homepath");
    Com_StartupVariable("fs_game");
    Com_StartupVariable("fs_copyfiles");
    Com_StartupVariable("fs_restrict");
    Com_StartupVariable("loc_language");

    SEH_InitLanguage();
    FS_Startup("main");
    SEH_Init_StringEd();
    SEH_UpdateLanguageInfo();
    FS_SetRestrictions();

#if COD2_RECONCILED
    if (FS_ReadFile("default_localize_mp.cfg", NULL) > 0)
        fs_defaultConfigName = "default_localize_mp.cfg";
    else if (FS_ReadFile("default_mp.cfg", NULL) > 0)
        fs_defaultConfigName = "default_mp.cfg";
    else
        Com_Error(0, "Couldn't load %s.  Make sure Call of Duty is run from the correct folder.", "default_localize_mp.cfg");
#else
    if (FS_ReadFile("default_mp.cfg", NULL) <= 0) {
        Com_Error(0, "Couldn't load %s.  Make sure Call of Duty is run from the correct folder.", "default_mp.cfg");
    }
#endif

    I_strncpyz(lastValidBase, fs_basepath->current.string, sizeof(lastValidBase));
    I_strncpyz(lastValidGame, fs_gameDirVar->current.string, sizeof(lastValidGame));
}
