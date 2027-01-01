#include "files.h"
#include <inttypes.h>
#include <stdio.h>
#include <string.h>

int main(int argc, char **argv)
{
    if (argc != 4) return 2;
    const char *game = argv[1], *out = argv[2], *action = argv[3];
    SpPath root, path;
    if (!SpRoots(game, out) || !SpDirectory(out) || !SpJoin(root, out, "window-profile") ||
        !SpDirectory(root) || !SpJoin(path, root, "options")) return 2;
    if (!strcmp(action, "read")) {
        SpBuffer data = {0};
        int ok = SpLocalFile(path, &data, 64) == 1;
        if (ok) ok = fwrite(data.data, 1, data.size, stdout) == data.size;
        SpClear(&data);
        return ok ? 0 : 2;
    }
    SpLock lock;
    int result = SpLockProfile(&lock, root);
    if (result != 1) return result == 0 ? 28 : 2;
    int ok = 0;
    if (!strcmp(action, "hold")) {
        puts("locked");
        fflush(stdout);
        ok = getchar() == 'x';
    } else if (!strcmp(action, "write")) {
        int64_t stamp;
        ok = SpWriteLocal(path, "value", 5) && SpStamp(root, &stamp);
        if (ok) printf("%" PRId64 "\n", stamp);
    } else if (!strcmp(action, "run")) {
        SpPath home;
        if (SpNewRun(home, out)) {
            puts(home);
            ok = 1;
        }
    } else if (!strncmp(action, "clean=", 6)) {
        if (strchr(action+6, '/') || strchr(action+6, '\\') || strncmp(action+6, "campaign-", 9)) return 2;
        if (SpJoin(path, out, action+6)) {
            SpRetireRun(path);
            ok = 1;
        }
    }
    SpUnlockProfile(&lock);
    return ok ? 0 : 2;
}
