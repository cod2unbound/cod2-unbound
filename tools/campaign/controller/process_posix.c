/* No shell. The archive data remains in an anonymous pipe. */
#include "files.h"
#include <errno.h>
#include <signal.h>
#include <stdlib.h>
#include <sys/wait.h>
#include <unistd.h>

int SpEnv(const char *name, const char *value)
{
    return !(value ? setenv(name, value, 1) : unsetenv(name));
}

int SpRun(const char *client, const char *game, const char *home, const SpBuffer *input)
{
    int ends[2];
    if (input->failed || pipe(ends)) return 2;
    pid_t pid = fork();
    if (!pid) {
        close(ends[1]);
        if (chdir(home) || dup2(ends[0], STDIN_FILENO) < 0) _exit(2);
        if (ends[0] != STDIN_FILENO) close(ends[0]);
        execl(client, client, game, (char *)NULL);
        _exit(2);
    }
    close(ends[0]);
    if (pid < 0) { close(ends[1]); return 2; }
    struct sigaction old, ignore = {.sa_handler = SIG_IGN};
    sigemptyset(&ignore.sa_mask);
    size_t sent = 0;
    if (!sigaction(SIGPIPE, &ignore, &old)) {
        while (sent < input->size) {
            ssize_t n = write(ends[1], input->data+sent, input->size-sent);
            if (n < 0 && errno == EINTR) continue;
            if (n <= 0) break;
            sent += n;
        }
        sigaction(SIGPIPE, &old, NULL);
    }
    close(ends[1]);
    int status;
    while (waitpid(pid, &status, 0) < 0)
        if (errno != EINTR) return 2;
    if (!WIFEXITED(status)) return 2;
    return sent == input->size || WEXITSTATUS(status) ? WEXITSTATUS(status) : 2;
}
