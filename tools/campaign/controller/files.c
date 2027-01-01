#include "files.h"
#include <stdio.h>
#include <string.h>

int SpJoin(SpPath path, const char *root, const char *name)
{
    size_t n = strlen(root);
    int sep = n && root[n-1] != '/' && root[n-1] != '\\';
    int len = snprintf(path, SP_PATH, "%s%s%s", root, sep ? "/" : "", name);
    return n && len > 0 && len < SP_PATH;
}
