/* Harmless child for the real launcher loop. Observe the actual input pipe,
   return one action per process, and leave the rest of the profile alone. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../client_lock.h"
#ifdef _WIN32
#include <windows.h>
#include "../win_long.h"
#include <io.h>
#include <fcntl.h>
#else
#include <signal.h>
#include <unistd.h>
#endif

static int Put(const char *file, const char *line)
{
    FILE *f = fopen(file, "wb");
    return f && fputs(line, f) >= 0 && !fclose(f);
}

static const char *Value(const char *name)
{
    return getenv(name) ? getenv(name) : "-";
}

int main(int argc, char **argv)
{
    if (!SpKeepClientLock()) return 110;
#ifndef _WIN32
    if (argc == 2 && !strcmp(argv[1], "observer")) {
        if (!Put("../observing", "ready")) return 105;
        for (int i = 0; i < 500; ++i) {
            if (!access("../done", F_OK)) return Put("../stopped", "ok") ? 0 : 106;
            usleep(20000);
        }
        return 107;
    }
#endif
#ifdef _WIN32
    _setmode(_fileno(stdin), _O_BINARY);
    _setmode(_fileno(stdout), _O_BINARY);
    wchar_t module[4096], working[4096];
    char boundary[261] = "C:\\";
    for (int n = 247; n <= 260; n++) {
        memset(boundary+3, 'a', n-3);
        boundary[n] = 0;
        if (!SpDiskPath(module, 4096, boundary) || !SpFolderPath(working, 4096, boundary) ||
            (module[0] == L'\\') != (n >= 260) || (working[0] == L'\\') != (n >= 248))
            return 114;
    }
    if (!GetModuleFileNameW(NULL, module, 4096) ||
        (wcslen(module) < MAX_PATH && !wcsncmp(module, L"\\\\?\\", 4)) ||
        (strlen(argv[0]) < MAX_PATH && !strncmp(argv[0], "\\\\?\\", 4))) {
        fputs("Unexpected extended executable name\n", stderr);
        return 112;
    }
    if (!SpEnterRun(SpPathEnv("COD2_CAMPAIGN_HOME"))) {
        fprintf(stderr, "Working directory error %lu\n", GetLastError());
        return 111;
    }
    if (!GetCurrentDirectoryW(4096, working) ||
        (wcslen(working) < 248 && !wcsncmp(working, L"\\\\?\\", 4))) {
        fputs("Unexpected extended working directory\n", stderr);
        return 113;
    }
#else
    struct sigaction action;
    if (sigaction(SIGPIPE, NULL, &action) || action.sa_handler != SIG_DFL) return 104;
#endif
    if (argc != 2 || !*argv[1] || !getenv("COD2_CAMPAIGN_HOME") ||
        strcmp(Value("HOME"), Value("COD2_CAMPAIGN_HOME")) ||
        strcmp(Value("HOME"), Value("CFFIXED_USER_HOME")) ||
        strcmp(Value("COD2X_TEST_SERVICE_URL"), "http://127.0.0.1:9") ||
        strcmp(Value("COD2X_TEST_UPDATER_ADDRESS"), "127.0.0.1:9") ||
        strcmp(Value("COD2X_TEST_UPDATER_URL"), "http://127.0.0.1:9/api/updater/check") ||
        strcmp(Value("COD2_CAMPAIGN_SLOTS"), "1") || getenv("COD2_CAMPAIGN_DRIVE") ||
        getenv("COD2_CAMPAIGN_SESSION") || getenv("COD2_CAMPAIGN_PROTECT_SQUAD")) return 93;
    char step[32], line[256];
    FILE *counter = fopen("../step", "rb");
    int n = 0;
    if (counter) {
        if (fscanf(counter, "%d", &n) != 1 || n < 0 || n >= 256) return 94;
        fclose(counter);
    }
    snprintf(step, sizeof(step), "%d", n+1);
    if (!Put("../step", step)) return 95;
    FILE *script = fopen("../actions", "rb");
    if (!script) return 96;
    for (int i = 0; i <= n; ++i) if (!fgets(line, sizeof(line), script)) return 97;
    fclose(script);
    int rc = atoi(line);
    if ((rc == 21 || rc == 24) && !Put(rc == 21 ? "next-stage" : "selection", line+3)) return 98;
    if (!n && getenv("SP_FIRST_OPTIONS") && !Put("options", getenv("SP_FIRST_OPTIONS"))) return 99;
    if (getenv("COD2_CAMPAIGN_REDUCED") && !strcmp(getenv("COD2_CAMPAIGN_REDUCED"),"1"))
        fputs("reduced ",stdout);
    printf("%s %s %d %d %d %d %s %s|", getenv("COD2_CAMPAIGN_MENU") ? "menu" : Value("COD2_CAMPAIGN_MAP"),
           Value("COD2_CAMPAIGN_SKILL"), !!getenv("COD2_CAMPAIGN_PROFILE"), !!getenv("COD2_CAMPAIGN_CREDITS"),
           !!getenv("COD2_CAMPAIGN_READ_SLOT"), !!getenv("COD2_CAMPAIGN_LOAD_ERROR"),
           Value("COD2_CAMPAIGN_SENSITIVITY"), Value("COD2_CAMPAIGN_KEYS"));
    unsigned char buf[8192];
    size_t bytes;
    while ((bytes = fread(buf, 1, sizeof(buf), stdin)))
        if (fwrite(buf, 1, bytes, stdout) != bytes) return 100;
#ifndef _WIN32
    if (getenv("SP_LAUNCH_OBSERVER")) {
        pid_t child = fork();
        if (child < 0) return 108;
        if (!child) {
            close(STDIN_FILENO);
            close(STDOUT_FILENO);
            close(STDERR_FILENO);
            execl(argv[0], argv[0], "observer", (char *)NULL);
            _exit(109);
        }
    }
#endif
    if (getenv("SP_WAIT_FOR_RELEASE")) {
        if (!Put("../alive", "ready")) return 102;
        for (int i = 0; i < 500; ++i) {
            FILE *done = fopen("../release", "rb");
            if (done) { fclose(done); return rc; }
#ifdef _WIN32
            Sleep(20);
#else
            usleep(20000);
#endif
        }
        return 103;
    }
    return ferror(stdin) ? 101 : rc;
}
