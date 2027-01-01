#include "PC/qcommon/cod2x_history147.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>

int main(void)
{
    char root[] = "history.XXXXXX";
    assert(mkdtemp(root));
    int dir = open(root,O_RDONLY|O_DIRECTORY);
    assert(dir >= 0);
    const char *suffixes[] = {".log",".log.pending.json"};
    const char *other = "cod2x_crash.my.log", *link = "cod2x_crash.20010101_123456.1.log";
    assert(!symlinkat(other,dir,link));
    assert(!mkdirat(dir,other,0700));
    for (int kind = 0; kind < 2; ++kind) {
        char name[80];
        for (int i = 0; i < 29; ++i) {
            snprintf(name,sizeof(name),"cod2x_crash.202612%02d_005959.123%s",1+i*7%29,suffixes[kind]);
            int fd = openat(dir,name,O_WRONLY|O_CREAT|O_EXCL,0600);
            assert(fd >= 0 && !close(fd));
        }
        CrashTrim147(root,suffixes[kind]);
        for (int i = 1; i <= 29; ++i) {
            snprintf(name,sizeof(name),"cod2x_crash.202612%02d_005959.123%s",i,suffixes[kind]);
            assert((unlinkat(dir,name,0) == 0) == (i > 9));
        }
    }
    assert(!unlinkat(dir,link,0) && !unlinkat(dir,other,AT_REMOVEDIR));
    close(dir);
    assert(!rmdir(root));
    puts("Crash logs and pending reports retained separately");
}
