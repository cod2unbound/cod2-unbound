/* A download that does not fit ends the join with one message box. The server
 * is not asked to send the same file over the game connection, nothing of the
 * file stays, and the next join downloads it as if nothing had happened. */
#include <assert.h>
#define COD2_OSPATH 1024
#include <errno.h>
#include <limits.h>
#include <setjmp.h>
#include <signal.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <unistd.h>

#define COD2_IS_PATCH_13 1
#define COD2_HOSTED 1
#define COD2_FEATURE_WWW_DOWNLOAD 1
#define COD2_RECONCILED 1
#define WEB_WASMFS 1
#define EMSCRIPTEN_KEEPALIVE
#define EM_ASM(...) ((void)0)

typedef struct { int type; unsigned char ip[4]; unsigned short port; } netadr_t;
typedef struct { int unused; } msg_t, webAddress_t;
typedef enum {
    DL_STATUS_IDLE, DL_STATUS_IN_PROGRESS, DL_STATUS_DONE, DL_STATUS_FAILED, DL_STATUS_CANCELLED
} dlStatus_t;
typedef struct {
    int realtime, downloadRestart, wwwDlDisconnected, wwwDlInProgress, downloadSize, downloadFlags, download;
    char downloadName[256], downloadTempName[256], originalDownloadName[64], servername[64], downloadList[64];
} clientStatic_t;
typedef struct { netadr_t serverAddress; char downloadName[64], downloadTempName[64]; } clientConnection_t;
typedef struct {
    int pad[4], cl_downloadSize, cl_downloadCount, cl_downloadTime, active;
    char cl_downloadName[64];
} LegacyHacks;
typedef struct { struct { int integer, enabled; } current; } dvar_t;

static clientStatic_t cls;
static clientConnection_t conn, *client = &conn, **clc_ptr = &client;
#define clc client
static LegacyHacks ui, *legacyHacks = &ui, **download_ui = &legacyHacks;
#define download_ui_ptr ((char **)download_ui)
static dvar_t off, *com_developer = &off, *cl_wwwDownload = &off;

static FILE *archive;
static int last_percent, pending, archive_error, archives_changed, reserve_pending;
static int fileRequest, downloadDoneSequence, waitingForNextDownload, waitingForDownloadState;
static char download_path[1024];
static const char *stage;
static dlStatus_t download_status = DL_STATUS_IDLE;
static unsigned char chunk[65536];

/* What the browser's storage can refuse, one at a time. */
static int cannot_create, cannot_move;
static FILE *open_file(const char *path, const char *mode)
{
    if (cannot_create && *mode != 'r') {
        errno = cannot_create;
        return NULL;
    }
    return fopen(path, mode);
}
static int move_file(const char *from, const char *to)
{
    if (!cannot_move) return rename(from, to);
    errno = EXDEV;
    return -1;
}
#include "cache.h"
static DownloadPart part;
#define fopen open_file
#define rename move_file

static char sent[256], box[256];
static int next_files, asked_server, shown;
static jmp_buf dropped;
static void Com_Error(int level, const char *format, ...)
{
    char text[sizeof(box)];
    va_list args;
    assert(level == 1);
    va_start(args, format);
    vsnprintf(text, sizeof(text), format, args);
    va_end(args);
    strcpy(box, text); /* one of the arguments can be the box itself */
    longjmp(dropped, 1);
}
static void Web_ArchiveProgress(const char *name, int percent) { shown = percent; }
#define Web_ArchiveURL(url, out, size) (snprintf(out, size, "%s", url), 1)
#define Web_FetchArchive(...) ((void)0)
#define FS_CreatePath(path) 0
#define NetHardening_ValidUrl(url) 1
#define NetHardening_ValidDownloadName(name, archive) 1
#define Com_Printf(...) ((void)0)
#define Com_DPrintf(...) ((void)0)
#define Com_sprintf snprintf
#define va(format, name) (snprintf(box, sizeof(box), format, name), box)
#define I_strncpyz(to, from, size) snprintf(to, size, "%s", from)
#define CL_AddReliableCommand(text) (strcat(sent, text), strcat(sent, ";"))
#define CL_NextDownload() (++next_files)
#define Cbuf_ExecuteText(when, text) (strcat(sent, text))
#define Dvar_GetString(name) "home"
#define Dvar_SetStringByName(name, value) abort()
#define FS_ReadFile(name, buffer) (abort(), 0)
#define FS_FreeFile(buffer) abort()
#define FS_BuildOSPath(home, name, extra, path, capacity) snprintf(path, capacity, "%s/%s/", home, name)
#define MSG_ReadString(msg) "http://files.invalid/mp_x.iwd"
#define MSG_ReadLong(msg) (longs[next_long++ & 1])
#define DL_DLIsMotd() 0
#define DL_GetStatus() download_status
#define CL_CheckWebAddress(text, page) (abort(), 0)
#define CL_PlainFileName(out, size, name) abort()
#define CL_WebQuestionAsk(page, file) abort()
static void DL_DownloadLoop(void) { pending = archive != NULL; }
static int longs[2], next_long;
#ifdef COD2_CODX
static int mirror;
#define Cod2x_ZpamDirectActive() mirror
#define Cod2x_ZpamDirectRemote() "main/mp_x"
#define Cod2x_ZpamDirectEnd(cancelled) (mirror = 0)
#define Cod2x_ZpamDirectURL(name, on, out, size) (snprintf(out, size, "http://mirror.invalid/mp_x.iwd"), mirror = 1)
static void CL_BeginDownload(const char *local, const char *remote) { ++asked_server; }
#endif
#include "no_room_source.h"

static const char words[] = "\x15" "Not enough room for main/mp_x.iwd. Free some space on this computer, then join again.";
static const char no_file[] =
    "\x15" "Could not save main/mp_x.iwd. Free some space on this computer or restart the browser, then join again.";

static void room(int bytes)
{
    struct rlimit limit;
    assert(!getrlimit(RLIMIT_FSIZE, &limit));
    limit.rlim_cur = bytes ? (rlim_t)bytes : limit.rlim_max;
    assert(!setrlimit(RLIMIT_FSIZE, &limit));
}

static int files_in(const char *folder)
{
    int count = 0;
    DIR *dir = opendir(folder);
    if (!dir) return 0;
    for (struct dirent *entry; (entry = readdir(dir));) count += *entry->d_name != '.';
    closedir(dir);
    return count;
}

/* The server's redirect, up to the point where the page starts to fetch. */
static int join(int flags)
{
    sent[0] = box[0] = 0;
    next_files = asked_server = next_long = 0;
    longs[1] = flags;
    strcpy(cls.servername, "192.0.2.1:28960");
    strcpy(cls.downloadName, "main/mp_x.iwd");
    strcpy(cls.downloadTempName, "main/mp_x.iwd.tmp");
    strcpy(cls.downloadList, "@next");
    if (setjmp(dropped)) return 0;
    CL_ParseWWWDownload(NULL);
    return cls.wwwDlInProgress;
}

/* The page's answer: a new file, with a validator when it can be resumed. */
static int body(int total, int blocks)
{
    if (total) strcpy((char *)chunk, "\"one\"");
    if (!Web_ResetArchive(total)) return 0;
    for (int i = 0; i < blocks; ++i) {
        memset(chunk, 'x', sizeof(chunk));
        memcpy(chunk, "PK", 2);
        int wrote = Web_WriteArchiveChunk(sizeof(chunk));
        if (wrote != 1) return wrote;
    }
    return 1;
}

static int frame(void)
{
    if (setjmp(dropped)) return 0;
    CL_WWWDownload();
    return 1;
}

static void ended(const char *text, int code)
{
    assert(!frame());
    assert(!strcmp(box, text) && shown == code);
    assert(!strstr(sent, "fail") && !strstr(sent, "reconnect") && !asked_server && !next_files);
    assert(!cls.wwwDlInProgress && !cls.wwwDlDisconnected && !cls.downloadName[0] && !cls.downloadList[0]);
    assert(!files_in("parts") && !files_in("home/main"));
}

static void ended_for_room(void) { ended(words, -2); }

static void next_join_works(int total)
{
    assert(join(0) && !part.offset);
    assert(body(total, 4) == 1);
    Web_FinishArchive(1);
    assert(frame() && !box[0] && next_files == 1);
    assert(!strcmp(sent, "wwwdl ack;wwwdl done;"));
    assert(!files_in("parts") && files_in("home/main") == 1);
    assert(!remove("home/main/mp_x.iwd"));
}

int main(void)
{
    signal(SIGXFSZ, SIG_IGN); /* the write falls short instead */
    assert(!mkdir("home", 0700) && !mkdir("home/main", 0700));
    conn.serverAddress.port = 28960;

    /* The disk fills up while the file arrives, with and without a resumable part, */
    for (int total = 0; total <= 262144; total += 262144) {
        /* while the player is connected, and after the server let go of them. */
        for (int flags = 0; flags <= 1; ++flags) {
            assert(join(flags));
            room(100000);
            assert(body(total, 4) == 0);
            Web_FinishArchive(-2);
            room(0);
            ended_for_room();
            next_join_works(total);
        }
    }
    puts("PASS a full disk ends the join, and the next one downloads the file");

    /* An interrupted file is kept and the server is asked, as before. */
    assert(join(0) && body(262144, 2) == 1);
    Web_FinishArchive(-7);
    assert(frame() && !box[0] && strstr(sent, "wwwdl fail;"));
    assert(files_in("parts") == 2);
    /* The rest of it does not fit according to the browser. */
    assert(join(0) && part.offset == 131072);
    Web_FinishArchive(-2);
    ended_for_room();
    next_join_works(262144);
    puts("PASS a saved part goes only when its rest does not fit");

    /* No new file can be made: at the start, or once the server's page answers. */
    cannot_create = EIO;
    assert(!join(0) && !strcmp(box, no_file) && !strcmp(sent, "wwwdl ack;"));
    cannot_create = 0;
    for (int total = 0; total <= 262144; total += 262144) {
        assert(join(0));
        cannot_create = EIO;
        assert(!body(total, 1));
        cannot_create = 0;
        ended(no_file, -9);
    }
    /* Nor can the saved part be opened again. */
    assert(join(0) && body(262144, 2) == 1);
    Web_FinishArchive(-7);
    assert(frame() && files_in("parts") == 2);
    cannot_create = EIO;
    assert(!join(0) && !strcmp(box, no_file) && !files_in("parts"));
    cannot_create = 0;
    /* A file that another page holds is no full computer. */
    cannot_create = EACCES;
    assert(!join(0) && !box[0] && strstr(sent, "wwwdl fail;") && shown == -3);
    cannot_create = 0;
    next_join_works(0);
    puts("PASS a file that cannot be made");

    /* Storage that cannot move a file needs room for a copy. */
    cannot_move = 1;
    assert(join(0) && body(0, 4) == 1);
    Web_FinishArchive(1);
    room(100000);
    ended_for_room();
    room(0);
    assert(join(0) && body(0, 4) == 1);
    Web_FinishArchive(1);
    cannot_create = EIO;
    ended(no_file, -9);
    cannot_create = 0;
    next_join_works(0);
    puts("PASS a copy that does not fit");
    cannot_move = 0;

#ifdef COD2_CODX
    /* The mod's own file host, which the client asks before the server. */
    assert(!setjmp(dropped));
    box[0] = sent[0] = 0;
    asked_server = next_files = 0;
    assert(CL_Cod2xDirectDownload("main/mp_x.iwd", "main/mp_x") && mirror);
    room(100000);
    assert(body(0, 4) == 0);
    Web_FinishArchive(-2);
    room(0);
    ended_for_room();
    assert(!mirror);
    cannot_create = EIO;
    if (!setjmp(dropped)) {
        CL_Cod2xDirectDownload("main/mp_x.iwd", "main/mp_x");
        assert(0);
    }
    assert(!strcmp(box, no_file) && !mirror);
    cannot_create = 0;
    next_join_works(0);
    puts("PASS the mod's own file host");
#endif
    return 0;
}
