#include "cod2_platform.h"
#include "cod2_host.h"

#include <errno.h>
#include <sys/stat.h>

/* The game page owns the player's folder through a lock of the browser (cod2-player-home), so one game at a time
 * writes here and the unfinished file can have one name: what a closed tab left behind is written over. The browser
 * replaces no file that is still open, so the old history is closed first. */
void Host_RewriteMatchHistory(const char *home, int (*writeHistory)(FILE *, FILE *, const char *), const char *reason)
{
    static const char *const folders[] = { "main", "main/stats" };
    char path[512], unfinished[520];
    FILE *input, *output;
    int complete;

    for (int i = 0; i < 2; ++i) {
        const int length = snprintf(path, sizeof(path), "%s/%s", home, folders[i]);
        if (length < 0 || length >= (int)sizeof(path) - 16 || (mkdir(path, 0700) && errno != EEXIST))
            return;
    }
    snprintf(path, sizeof(path), "%s/main/stats/matches.jsonl", home);
    snprintf(unfinished, sizeof(unfinished), "%s.tmp", path);

    input = fopen(path, "rb");
    if (!input && errno != ENOENT)
        return; /* there is a history that cannot be read now: leave it as it is */
    output = fopen(unfinished, "wb");
    complete = output && writeHistory(input, output, reason);
    if (output && fclose(output))
        complete = 0;
    if (input)
        fclose(input);
    if (output && (!complete || rename(unfinished, path)))
        remove(unfinished);
}
