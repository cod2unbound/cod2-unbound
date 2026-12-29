/* Run against a temporary synthetic profile, never a desktop installation. */
#include <assert.h>
#define COD2_OSPATH 1024
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/stat.h>

typedef int fileHandle_t;
typedef int qboolean;
typedef struct { struct { struct { FILE *o; } file; } handleFiles; char name[256]; } fileHandleData_t;
static fileHandleData_t fsh[2];
static struct { struct { char *string; } current; } home, *fs_homepath = &home;
static char fs_gamedir[] = "main";
#define FS_FileOpen fopen
#define FS_FileClose fclose
#define FS_CreatePath(path) 0
#define FS_HandleForFile(i) 1
#define Com_Memset memset
#define I_strncpyz(dest, source, len) snprintf(dest, len, "%s", source)
static void FS_BuildOSPath(const char *base, const char *game, const char *name, char *out, size_t capacity)
{
    assert(!strcmp(game, "main"));
    int len = snprintf(out, capacity, "%s/%s", base, name);
    assert(len > 0 && (size_t)len < capacity);
}

/* Compile both sides into one test so each one reads the other's output. */
#undef COD2_CODX
#define FS_LoadProfileLimits LoadOriginal
#define FS_WriteConfigAtomically WriteOriginal
#include "web/seams/com_files/03.inc"
#undef FS_LoadProfileLimits
#undef FS_WriteConfigAtomically
#define COD2_CODX 1
#define savedLimits extendedLimits
#define limitsPath extendedPath
#define FS_LoadProfileLimits LoadExtended
#define FS_WriteConfigAtomically WriteExtended
#include "web/seams/com_files/03.inc"

static int restored;
static char values[5][32];
void Dvar_SetCommand(const char *name, const char *value)
{
    for (size_t i = 0; i < PROFILE_LIMIT_COUNT; i++) {
        if (!strcmp(profileLimits[i].name, name)) {
            assert(i < 5);
            snprintf(values[i], sizeof(values[i]), "%s", value);
            restored++;
            return;
        }
    }
    abort();
}

void Dvar_WriteDeferred(FILE *stream) { fputs("seta retained \"yes\"\n", stream); }

static const char *body;
static void write_body(int handle)
{
    assert(fputs(body, fsh[handle].handleFiles.file.o) >= 0);
}

int main(void)
{
    char folder[COD2_OSPATH] = "/tmp/web-profile-XXXXXX";
    home.current.string = mkdtemp(folder);
    assert(home.current.string);
    size_t root = strlen(folder);
    while (strlen(folder) < 900) {
        size_t used = strlen(folder), end = used + 200;
        if (end > 900) end = 900;
        folder[used++] = '/';
        memset(folder + used, 'p', end - used);
        folder[end] = 0;
        assert(!mkdir(folder, 0700));
    }
    assert(strlen(folder) == 900);
    body = "seta cl_maxpackets \"125\"\nseta snaps \"40\"\nseta r_lodScale \"0.75\"\n"
           "seta vid_xpos \"-4097\"\nseta vid_ypos \"100000\"\nseta sensitivity \"2\"\n";
    assert(WriteExtended("A.cfg", write_body));
    LoadOriginal("A.cfg");
    body = "seta cl_maxpackets \"30\"\nseta snaps \"20\"\nseta sensitivity \"6\"\n";
    assert(WriteOriginal("A.cfg", write_body));
    LoadOriginal("A.cfg");
    assert(WriteOriginal("A.cfg", write_body));
    assert(WriteOriginal("other.cfg", write_body));
    LoadExtended("other.cfg");
    assert(restored == 0);
    FILE *other = fopen(extendedPath, "rb");
    char copy[1024] = {0};
    assert(other && fread(copy, 1, sizeof(copy)-1, other) > 0);
    assert(!fclose(other) && !strcmp(copy, body));
    LoadExtended("A.cfg");
    assert(restored == 5);
    FILE *saved = fopen(extendedPath, "rb");
    char text[1024] = {0};
    assert(saved && fread(text, 1, sizeof(text)-1, saved) > 0);
    assert(!fclose(saved));
    assert(strstr(text, "seta sensitivity \"6\"\n"));
    assert(!strstr(text, "// extended sensitivity"));
    assert(strstr(text, "seta retained \"yes\"\n"));
    assert(!strcmp(values[0],"125") && !strcmp(values[1],"40"));
    assert(!strcmp(values[2],"-4097") && !strcmp(values[3],"100000"));
    assert(!strcmp(values[4],"0.75"));

    /* A new config can replace a pending value without erasing others. */
    restored = 0;
    LoadOriginal("A.cfg");
    FS_ImportProfileLimits("seta snaps \"25\"\nseta cl_maxpackets \"111\"\n");
    assert(WriteOriginal("A.cfg", write_body));
    LoadExtended("A.cfg");
    assert(restored == 4 && !strcmp(values[0],"111"));
    restored = 0;
    assert(WriteExtended("A.cfg", write_body));
    LoadExtended("A.cfg");
    assert(restored == 0);

    LoadOriginal("new.cfg");
    assert(WriteOriginal("new.cfg", write_body));
    LoadExtended("new.cfg");
    assert(restored == 0);
    body = "// extended snaps \"41\"\n// extended snaps \"1e2\"\n"
           "// extended cl_maxpackets \"125\"; quit\n// extended r_lodScale \"nan\"\n"
           "// extended r_lodScale \"1e999\"\n// extended vid_xpos \"-100001\"\n"
           "// extended vid_ypos \"4096\"\n// extended other \"42\"\n";
    assert(WriteOriginal("junk.cfg", write_body));
    LoadExtended("junk.cfg");
    assert(restored == 0);
    const char *names[] = {"A.cfg", "other.cfg", "new.cfg", "junk.cfg"};
    for (size_t i = 0; i < sizeof(names)/sizeof(names[0]); ++i) {
        char path[COD2_OSPATH];
        FS_BuildOSPath(folder, fs_gamedir, names[i], path, sizeof(path));
        assert(!remove(path));
    }
    while (strlen(folder) > root) {
        assert(!rmdir(folder));
        *strrchr(folder, '/') = 0;
    }
    assert(!rmdir(folder));
    puts("PASS edition limits, profile isolation, repeated saves, explicit imports and rejected values");
}
