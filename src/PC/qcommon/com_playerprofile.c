#include "common_types.h"
#if COD2_HOSTED
#include "com_playerprofile/01.inc"
#endif
#include "imports.h"
#include <stdarg.h>
#include <string.h>
#if defined(COD2_X64)
#include <stdlib.h>
#endif

extern const dvar_t *com_playerProfile;
extern const dvar_t *ui_playerProfileAlreadyChosen;

extern void Com_Error(int level, const char *fmt, ...);
extern int Com_sprintf(char *dest, int size, const char *fmt, ...);
extern const char *Com_Parse(const char **buf);
extern void Com_Printf(const char *fmt, ...);
extern void Com_ExecStartupConfigs(const char *configFile);
extern void Com_CheckSetRecommended(void);
extern void Cbuf_ExecuteText(int exec_when, const char *text);
extern void Cbuf_AddText(const char *text);
extern void Dvar_ResetDvars(unsigned int filter, DvarSetSource setSource);
extern Bool Dvar_AnyLatchedValues(void);
extern void Dvar_SetString(const dvar_t *dvar, const char *value);
#if !COD2_HOSTED
extern const dvar_t *Dvar_RegisterInt(const char *name, int value, int min, int max, unsigned int flags);
extern const dvar_t *Dvar_RegisterString(const char *name, const char *value, unsigned int flags);
#endif
extern void Dvar_ChangeResetValue(const dvar_t *dvar, DvarValue value);
extern int FS_ReadFile(const char *qpath, void **buffer);
extern void FS_FreeFile(void *buffer);
extern const char **FS_ListFiles(const char *path, const char *extension, int behavior, int *numfiles, int allocTrackType);
extern void FS_FreeFileList(const char **list, int allocTrackType);
extern void FS_BuildOSPath(const char *base, const char *game, const char *qpath, char *ospath, size_t capacity);
extern qboolean FS_CreatePath(char *OSPath);
extern qboolean FS_WriteFile(const char *qpath, const void *buffer, int size);
extern int I_stricmp(const char *s1, const char *s2);
extern void I_strncpyz(char *dest, const char *src, int destsize);
extern qboolean Sys_RemoveDirTree(const char *path);

extern const dvar_t *fs_basepath;
#if COD2_RECONCILED
extern const dvar_t *fs_homepath;
#endif
extern char fs_gamedir[256];

extern void *imp_fs_basepath;
extern void *imp_fs_gamedir;

Bool Com_HasPlayerProfile(void);
int Com_BuildPlayerProfilePath(char *path, int pathSize, const char *format, ...);
int Com_BuildPlayerProfilePathForPlayer(char *path, int pathSize, const char *playerName, const char *format, ...);
Bool Com_DeletePlayerProfile(const char *profileName);
void Com_ChangePlayerProfile(const char *profileName);
void Com_InitPlayerProfiles(void);
Bool Com_NewPlayerProfile(const char *profileName);

static inline __attribute__((always_inline)) int Com_PlayerProfileExists(const char *profileName)
{
    int dirCount;
    const char **dirs;
    int i;
    int found;

    if (profileName[0] == '\0')
        return 0;

    dirs = FS_ListFiles("players", "/", 1, &dirCount, 3);
    found = 0;
    if (dirCount > 0) {
        for (i = 0; i < dirCount; i++) {
            if (I_stricmp(dirs[i], profileName) == 0) {
                found = 1;
                break;
            }
        }
    }
    FS_FreeFileList(dirs, 3);
    return found;
}

static inline __attribute__((always_inline)) void Com_SetPlayerProfileAndExec(const char *profileName)
{
    char configFile[64];

    Dvar_SetString(com_playerProfile, profileName);
    Com_BuildPlayerProfilePath(configFile, 64, "config_mp.cfg");
    Com_ExecStartupConfigs(configFile);
}

Bool Com_HasPlayerProfile(void)
{
    return com_playerProfile->current.string[0] != '\0';
}

static inline __attribute__((always_inline)) int Com_BuildPlayerProfilePathInternal(char *path, int pathSize, const char *playerName, const char *format, va_list vargs)
{
    int prefixLength;
    int suffixLength;
    int totalLength;

    prefixLength = Com_sprintf(path, pathSize, "players/%s/", playerName);
    if (prefixLength < 0 || prefixLength >= pathSize) {
        return pathSize;
    }

    suffixLength = vsnprintf(path + prefixLength, pathSize - prefixLength, format, vargs);
    totalLength = prefixLength + suffixLength;
    if (suffixLength < 0 || totalLength >= pathSize) {
        path[pathSize - 1] = '\0';
        return pathSize;
    }

    return totalLength;
}

int Com_BuildPlayerProfilePath(char *path, int pathSize, const char *format, ...)
{
    va_list vargs;

    if (com_playerProfile->current.string[0] == '\0') {
        Com_Error(0, "No player is selected. Choose a player in the launcher and try again.\n");
    }

    va_start(vargs, format);
    {
        int result;
        result = Com_BuildPlayerProfilePathInternal(path, pathSize, com_playerProfile->current.string, format, vargs);
        va_end(vargs);
        return result;
    }
}

int Com_BuildPlayerProfilePathForPlayer(char *path, int pathSize, const char *playerName, const char *format, ...)
{
    va_list vargs;
    int result;

    va_start(vargs, format);
    result = Com_BuildPlayerProfilePathInternal(path, pathSize, playerName, format, vargs);
    va_end(vargs);
    return result;
}

Bool Com_DeletePlayerProfile(const char *profileName)
{
    int dirCount;
    int found;
    char profilePath[64];
    char osPath[COD2_OSPATH];

    found = Com_PlayerProfileExists(profileName);

    if (!found) {
        return 0;
    }

    Com_BuildPlayerProfilePathForPlayer(profilePath, 64, profileName, "");

#if COD2_RECONCILED
    FS_BuildOSPath(fs_homepath->current.string, fs_gamedir, profilePath, osPath, sizeof(osPath));
#else
    FS_BuildOSPath((fs_basepath)->current.string, (const char *)imp_fs_gamedir, profilePath, osPath, sizeof(osPath));
#endif

    if (!Sys_RemoveDirTree(osPath)) {
        return 0;
    }

    if (I_stricmp(profileName, com_playerProfile->current.string) == 0) {
        Dvar_SetString(com_playerProfile, "");
    }

    return 1;
}

void Com_ChangePlayerProfile(const char *profileName)
{
    char cachedName[64];
    int dirCount;
    int found;
    char configFile[64];

    if (I_stricmp(profileName, com_playerProfile->current.string) == 0) {
        return;
    }

    I_strncpyz(cachedName, profileName, 64);

    found = Com_PlayerProfileExists(cachedName);

    if (!found) {
        return;
    }

    FS_WriteFile("players/active.txt", cachedName, strlen(cachedName));

    Cbuf_ExecuteText(0, "disconnect");

    Dvar_ResetDvars(0xffffffff, DVAR_SOURCE_EXTERNAL);

    Com_SetPlayerProfileAndExec(cachedName);

    Com_CheckSetRecommended();

    if (Dvar_AnyLatchedValues()) {
        Cbuf_AddText("snd_restart\n");
    }
}

void Com_InitPlayerProfiles(void)
{
    void *buf;
    const char *bufPtr;
    const char *profileName;
    int dirCount;

    ui_playerProfileAlreadyChosen = Dvar_RegisterInt("ui_playerProfileAlreadyChosen", 0, 0, 1, 0x1200);
    {
        DvarValue resetVal;
        resetVal.integer = 1;
        Dvar_ChangeResetValue(ui_playerProfileAlreadyChosen, resetVal);
    }

    com_playerProfile = Dvar_RegisterString("com_playerProfile", "", 0x1040);

#if COD2_APPLE_SDK && defined(DEDICATED)
    /* A dedicated server has no player profiles. The Linux 1.3 server runs
     * Com_StartupConfigs here, which executes one fixed file. */
    Com_ExecStartupConfigs("config_mp_server.cfg");
    return;
#endif

    if (FS_ReadFile("players/active.txt", &buf) >= 0) {
        bufPtr = (const char *)buf;
        profileName = Com_Parse(&bufPtr);
        FS_FreeFile(buf);
    } else {
        profileName = "";
    }

    if (!Com_PlayerProfileExists(profileName)) {
#ifndef DEDICATED
        /* A direct start has no launcher to create the first player. Leave an existing
         * choice to the profile menu, ignoring hidden folders just as that menu does. */
        const char **dirs = FS_ListFiles("players", "/", 1, &dirCount, 3);
        int i;
        for (i = 0; i < dirCount && dirs[i][0] == '.'; ++i) {}
        FS_FreeFileList(dirs, 3);
        if (i == dirCount) {
            extern void Dvar_SetInt(const dvar_t *dvar, int value);
            if (!Com_NewPlayerProfile("default") || !Com_PlayerProfileExists("default") ||
                !FS_WriteFile("players/active.txt", "default", 7)) {
                Com_Error(0, "Could not save a new player. Check that you can write to the players folder.\n");
                return;
            }
            Com_SetPlayerProfileAndExec("default");
            Dvar_SetInt(ui_playerProfileAlreadyChosen, 1);
            return;
        }
#endif
        Com_ExecStartupConfigs(0);
        return;
    }

    Com_SetPlayerProfileAndExec(profileName);

#if defined(COD2_X64)
    /* A launcher that has already chosen the profile for this start says so. The
     * game's Select Profile menu then closes as it does once a choice was made,
     * instead of asking again whenever more than one profile exists. */
    if (getenv("COD2_PROFILE_CHOSEN")) {
        extern void Dvar_SetInt(const dvar_t *dvar, int value);
        Dvar_SetInt(ui_playerProfileAlreadyChosen, 1);
    }
#endif
}

Bool Com_NewPlayerProfile(const char *profileName)
{
    int dirCount;
    int found;
    char profilePath[64];
    char osPath[COD2_OSPATH];

    found = Com_PlayerProfileExists(profileName);

    if (found) {
        Com_Printf("Profile '%s' already exists\n", profileName);
        return 0;
    }

    Com_BuildPlayerProfilePathForPlayer(profilePath, 64, profileName, "");

#if COD2_RECONCILED
    FS_BuildOSPath(fs_homepath->current.string, fs_gamedir, profilePath, osPath, sizeof(osPath));
#else
    FS_BuildOSPath((fs_basepath)->current.string, (const char *)imp_fs_gamedir, profilePath, osPath, sizeof(osPath));
#endif

    if (FS_CreatePath(osPath)) {
        Com_Printf("Unable to create new profile path: %s\n", osPath);
        return 0;
    }

    return 1;
}
