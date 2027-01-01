#include "common_types.h"
#include "imports.h"
#if COD2_HOSTED
#include <emscripten.h>
#endif

#if !defined(__EMSCRIPTEN__) && defined(COD2_ENABLE_NULL_CALL_RECOVERY)
#include <signal.h>
#include <sys/ucontext.h>
#endif
#if COD2_LINUX_CLIENT
#include <signal.h>
#endif
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#if defined(__APPLE__) && defined(COD2_X64) && !defined(DEDICATED)
#include <pthread/qos.h>
#endif
#if defined(__APPLE__) && defined(COD2_X64)
#include <sys/resource.h>
#include <sys/select.h>
#endif
#if !defined(__EMSCRIPTEN__) && defined(COD2_ENABLE_NULL_CALL_RECOVERY)
#define __USE_GNU
#include <ucontext.h>
#endif

extern int WinMain(HINSTANCE hInstance, HINSTANCE hPrevInstance, LPSTR lpCmdLine, int nCmdShow);

#if defined(COD2_X64)
#include <sys/statvfs.h>
/* Free bytes for this account on the disk that holds the file's folder, or -1
 * when it cannot be read. Used before a server download is written. */
long long Sys_DiskFreeBytes(const char *path)
{
    char folder[1024];
    const char *slash = strrchr(path, '/');
    size_t length = slash ? (size_t)(slash - path) : 0;
    struct statvfs volume;

    if (length >= sizeof(folder))
        return -1;
    if (length)
        memcpy(folder, path, length);
    else
        folder[length++] = '.';
    folder[length] = '\0';
    if (statvfs(folder, &volume) != 0)
        return -1;
    return (long long)volume.f_bavail * (long long)volume.f_frsize;
}
#endif

typedef struct {
    const char *value;
    UInt32 reserved[6];
} MacGameEngineProductTagStorage;

__attribute__((used)) static const char *kBuildTag = "Posted-04/18/06";
__attribute__((used)) static MacGameEngineProductTagStorage kProductTag = {
    "2FF037E8990B11DAA29C000A95675086",
    {0, 0, 0, 0, 0, 0},
};

#if !defined(__EMSCRIPTEN__) && defined(COD2_ENABLE_NULL_CALL_RECOVERY)
static int null_call_count = 0;
static int segfault_count = 0;

static void null_call_handler(int sig, siginfo_t *info, void *ucontext)
{
    ucontext_t *ctx = (ucontext_t *)ucontext;
    unsigned int eip = ctx->uc_mcontext.gregs[14];

    if (eip == 0) {
        unsigned int *esp = (unsigned int *)(unsigned long)ctx->uc_mcontext.gregs[7];
        unsigned int retaddr = *esp;
        null_call_count++;
        if (null_call_count <= 50) {
            fprintf(stderr, "NULL_CALL #%d from 0x%08x\n", null_call_count, retaddr);
        }
        ctx->uc_mcontext.gregs[7] = (unsigned int)(unsigned long)(esp + 1);
        ctx->uc_mcontext.gregs[14] = retaddr;
        ctx->uc_mcontext.gregs[11] = 0;
        return;
    }

    segfault_count++;
    if (segfault_count > 50000) {
        fprintf(stderr, "Too many segfaults (%d), aborting at EIP=0x%08x\n", segfault_count, eip);
        signal(SIGSEGV, SIG_DFL);
        raise(SIGSEGV);
        return;
    }

    {
        unsigned int ebp = ctx->uc_mcontext.gregs[6];
        if (ebp > 0x08000000 && ebp < 0xfffff000) {
            unsigned int *frame = (unsigned int *)(unsigned long)ebp;
            unsigned int saved_ebp = frame[0];
            unsigned int ret_addr = frame[1];
            if (ret_addr > 0x08000000 && ret_addr < 0x09000000) {
                if (segfault_count <= 50)
                    fprintf(stderr, "SEGFAULT #%d at EIP=0x%08x, returning to 0x%08x\n", segfault_count, eip, ret_addr);
                ctx->uc_mcontext.gregs[6] = saved_ebp;
                ctx->uc_mcontext.gregs[7] = (unsigned int)(unsigned long)(frame + 2);
                ctx->uc_mcontext.gregs[14] = ret_addr;
                ctx->uc_mcontext.gregs[11] = 0;
                return;
            }
        }

        fprintf(stderr, "SEGFAULT at 0x%08x, cannot recover (EBP=0x%08x)\n", eip, ebp);
    }

    signal(SIGSEGV, SIG_DFL);
    raise(SIGSEGV);
}

static void install_null_call_handler(void)
{
    struct sigaction sa;
    sa.sa_sigaction = null_call_handler;
    sa.sa_flags = SA_SIGINFO;
    sigemptyset(&sa.sa_mask);
    sigaction(SIGSEGV, &sa, NULL);
}
#endif

static void Linux_FixupDataPointers(void)
{
    extern unsigned char legacyHacks[32];
    extern unsigned char legacyHacksArray[1792];
    extern void *cmd_text;
    extern char cmd_texts[];

    *(void **)legacyHacks = legacyHacksArray;
    cmd_text = cmd_texts;
}

Boolean CMacGameEngine_ProcessAllEvents(void)
{
    return 0;
}

void CMacGameEngine_Quit(void)
{
}

void CMacGameEngine_DrawSplashScreen(const char *inFileName)
{
#if defined(COD2_X64) && defined(__APPLE__) && !defined(DEDICATED)
    extern const char *Dvar_GetString(const char *name);
    extern char *Sys_DefaultInstallPath(void);
    extern void MacWindow_DrawSplash(const char *directory);
    const char *directory = Dvar_GetString("fs_basepath");
    (void)inFileName;
    /* Windows loads the user's cod.bmp, rather than the Mac-only cod.png. */
    MacWindow_DrawSplash(directory[0] ? directory : Sys_DefaultInstallPath());
#else
    (void)inFileName;
#endif
}

int UpdateSystemActivity(int activity)
{
#if defined(__APPLE__) && defined(COD2_X64)
    extern int MacRuntime_UserActivity(void);
    (void)activity;
    return MacRuntime_UserActivity();
#else
    (void)activity;
    return 0;
#endif
}

#if COD2_IS_PATCH_13

#if !defined(__APPLE__) && !COD2_HOSTED
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <sys/wait.h>
#include <unistd.h>

/* Starts xdg-open without a shell. A child in between ends at once, so the opener
   belongs to init; the pipe closes when the opener starts and says so when it cannot. */
static int Linux_OpenAddress(const char *address)
{
    int ends[2], status = 0, failed = 0;
    ssize_t got;
    pid_t child;

    if (pipe(ends) != 0)
        return 0;
    child = fork();
    if (child == 0) {
        pid_t opener;
        close(ends[0]);
        fcntl(ends[1], F_SETFD, FD_CLOEXEC);
        opener = fork();
        if (opener == 0) {
            int quiet = open("/dev/null", O_RDWR);
            if (quiet >= 0) {
                dup2(quiet, 0);
                dup2(quiet, 1);
                dup2(quiet, 2);
            }
            execlp("xdg-open", "xdg-open", address, (char *)NULL);
        }
        if (opener <= 0) {
            failed = 1;
            if (write(ends[1], &failed, sizeof(failed)) < 0)
                _exit(1);
        }
        _exit(0);
    }
    close(ends[1]);
    if (child < 0) {
        close(ends[0]);
        return 0;
    }
    do {
        got = read(ends[0], &failed, sizeof(failed));
    } while (got < 0 && errno == EINTR);
    close(ends[0]);
    while (waitpid(child, &status, 0) < 0 && errno == EINTR)
        ;
    return got == 0 && WIFEXITED(status) && WEXITSTATUS(status) == 0;
}
#endif

#if defined(COD2_CODX_147) && COD2_CODX_147
#if COD2_HOSTED
#include "linux_common/02.inc"
#elif !defined(__APPLE__)
#include <sys/syscall.h>
int Sys_RenameRecording(const char *from, const char *to)
{
    return !syscall(SYS_renameat2, AT_FDCWD, from, AT_FDCWD, to, 1 /* RENAME_NOREPLACE */);
}

int Sys_TrashRecording(const char *path)
{
    /* GIO uses the desktop trash for the file's volume and fails if
       that volume offers no trash. Never request a permanent delete. */
    pid_t child = fork();
    if (child < 0)
        return 0;
    if (!child) {
        execl("/usr/bin/gio", "gio", "trash", "--", path, (char *)NULL);
        _exit(127);
    }
    int status;
    pid_t result;
    do {
        result = waitpid(child, &status, 0);
    } while (result < 0 && errno == EINTR);
    return result == child && WIFEXITED(status) && WEXITSTATUS(status) == 0;
}

void Sys_RevealLocalFile(const char *path, int recording)
{
    (void)recording;
    char *file = realpath(path, NULL);
    if (!file)
        return;
    char *last = strrchr(file, '/');
    if (last && last != file) {
        *last = 0;
        Linux_OpenAddress(file);
    }
    free(file);
}
#endif

#endif
/* An http or https address, checked by the caller. Opens it in the player's browser
   and leaves the game running. 1 when the system took it. */
int Sys_OpenWebPage(const char *address)
{
#if defined(__APPLE__) && defined(COD2_X64)
    extern int MacLaunch_OpenURL(const char *text);
    return MacLaunch_OpenURL(address);
#elif defined(__APPLE__) || COD2_HOSTED
    (void)address;
    return 0;
#else
    return Linux_OpenAddress(address);
#endif
}

void Sys_OpenURL(const char *url, int activate)
{
#if COD2_HOSTED
#include "linux_common/01.inc"
#elif defined(__APPLE__) && defined(COD2_X64)
    extern int MacLaunch_OpenURL(const char *text);
    extern void Cbuf_ExecuteText(int exec_when, const char *text);
    if (MacLaunch_OpenURL(url) && activate)
        Cbuf_ExecuteText(2, "quit\n");
#elif COD2_LINUX_CLIENT
    extern void Cbuf_ExecuteText(int exec_when, const char *text);
    if (url && (!strncmp(url, "https://", 8) || !strncmp(url, "http://", 7)) &&
        Linux_OpenAddress(url) && activate)
        Cbuf_ExecuteText(2, "quit\n");
#else
    char cmd[1100];
    (void)activate;
    if (!url || !url[0])
        return;

    if (strchr(url, '\''))
        return;
    snprintf(cmd, sizeof(cmd), "xdg-open '%s' >/dev/null 2>&1 &", url);
    if (system(cmd) != 0)
        Com_Printf("Sys_OpenURL: failed to open %s\n", url);
#endif
}
#endif

#if defined(__APPLE__) && defined(COD2_X64)
/* A program started from Finder or by launchd may hold 256 files open at once, and
 * the game keeps every .iwd archive open: its own, and those of a server's mods and
 * custom maps. Past the limit an archive silently fails to open. Ask for 1024, or
 * for what the system allows if that is less. Not more: the network code waits on
 * its sockets with select(), whose descriptor sets end at FD_SETSIZE. */
static void Mac_RaiseOpenFileLimit(void)
{
    struct rlimit limit;
    rlim_t want = FD_SETSIZE;

    if (getrlimit(RLIMIT_NOFILE, &limit) != 0)
        return;
    if (limit.rlim_max != RLIM_INFINITY && want > limit.rlim_max)
        want = limit.rlim_max;
    if (limit.rlim_cur == RLIM_INFINITY || limit.rlim_cur >= want)
        return;
    limit.rlim_cur = want;
    if (setrlimit(RLIMIT_NOFILE, &limit) != 0)
        fprintf(stderr, "CoD2-native open-file limit stays as it was\n");
}
#endif

int main(int argc, char **argv)
{
#if defined(__APPLE__) && defined(COD2_X64)
    Mac_RaiseOpenFileLimit();
#endif
#if defined(__APPLE__) && defined(COD2_X64) && !defined(DEDICATED)
    int qosError = pthread_set_qos_class_self_np(QOS_CLASS_USER_INTERACTIVE, 0);
    if (qosError)
        fprintf(stderr, "CoD2-native main thread QoS failed: %d\n", qosError);
#endif
#if defined(__EMSCRIPTEN__) && defined(COD2_CODX) && COD2_CODX
    /* cmdLine remains available in the console after the browser event loop takes over. */
    static char cmdLine[4096];
#else
    char cmdLine[4096];
#endif
    int i;
    int offset;

#if COD2_LINUX_CLIENT
    /* The launcher can quit while the game stays open. A diagnostic written
       to its closed pipe must fail like a write to a full log, not kill us. */
    signal(SIGPIPE, SIG_IGN);
#endif
    cmdLine[0] = '\0';
    offset = 0;
#if defined(__APPLE__) && defined(COD2_X64) && !defined(DEDICATED) && (!defined(COD2_ENGINE_ONLY) || (defined(COD2_CODX) && COD2_CODX))
    extern int Cod2xNativeApp_Arguments(char *, int);
    offset = Cod2xNativeApp_Arguments(cmdLine, sizeof(cmdLine));
    if (offset < 0) {
        fprintf(stderr, "CoD2-native bundle launch arguments exceed the command-line limit\n");
        return 1;
    }
#endif
    for (i = 1; i < argc; i++) {
        size_t len = strlen(argv[i]);
        if (len + (offset > 0) >= sizeof(cmdLine) - offset) {
            fprintf(stderr, "The launch options are too long. Shorten the folder paths or remove some options.\n");
            return 1;
        }
        if (offset > 0)
            cmdLine[offset++] = ' ';
        memcpy(cmdLine + offset, argv[i], len);
        offset += (int)len;
    }
    cmdLine[offset] = '\0';

#if !defined(__EMSCRIPTEN__) && defined(COD2_ENABLE_NULL_CALL_RECOVERY)
    install_null_call_handler();
#endif

    Linux_FixupDataPointers();
    return WinMain(0, 0, cmdLine, 0);
}
