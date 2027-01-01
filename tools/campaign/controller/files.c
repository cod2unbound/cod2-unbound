#include "files.h"
#include <stdio.h>
#include <string.h>

int SpJoin(SpPath path, const char *root, const char *name)
{
    size_t n = strlen(root);
    int sep = n && root[n-1] != '/' && root[n-1] != '\\';
    int len = snprintf(path, SP_PATH, "%s%s%s", root, sep ? "/" : "", name);
#ifdef _WIN32
    if (n && n < SP_PATH && path[n-1] == '\\') path[n-1] = '/';
#endif
    return n && len > 0 && len < SP_PATH;
}

/* Collect only private folders created by this controller, under the
   lock shared with every live game. Developer runs have no marker. */
int SpMarkRun(const char *run)
{
    const char *leaf = strrchr(run, '/');
    SpPath path;
    return leaf && SpJoin(path, run, ".campaign-run") &&
           SpWriteLocal(path, leaf+1, strlen(leaf+1));
}

void SpCollectEntry(const char *output, const char *name)
{
    if (strncmp(name, "campaign-", 9) || !name[9] || strlen(name) >= 64) return;
    SpPath run, path;
    SpBuffer marker = {0};
    if (SpJoin(run, output, name) && SpJoin(path, run, ".campaign-run") &&
        SpLocalFile(path, &marker, 64) == 1 && marker.size == strlen(name) &&
        !memcmp(marker.data, name, marker.size)) SpRetireRun(run);
    SpClear(&marker);
}
