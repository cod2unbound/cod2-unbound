#ifndef COD2X_HISTORY147_H
#define COD2X_HISTORY147_H
#include <dirent.h>
#include <fcntl.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

/* Only the timestamped, per-process names produced by the crash handler
   belong to this queue. Keep each kind independently of report consent. */
static int CrashName147(const char *name, const char *suffix)
{
    const char prefix[] = "cod2x_crash.";
    if (strncmp(name,prefix,sizeof(prefix)-1)) return 0;
    const char *p = name + sizeof(prefix)-1;
    if (strspn(p,"0123456789") != 8 || p[8] != '_') return 0;
    p += 9;
    if (strspn(p,"0123456789") != 6 || p[6] != '.') return 0;
    p += 7;
    size_t digits = strspn(p,"0123456789");
    return digits > 0 && digits <= 10 && !strcmp(p+digits,suffix);
}

static void CrashTrim147(const char *path, const char *suffix)
{
    int fd = open(path,O_RDONLY|O_DIRECTORY|O_NOFOLLOW|O_CLOEXEC);
    if (fd < 0) return;
    DIR *dir = fdopendir(fd);
    if (!dir) { close(fd); return; }
    char newest[20][64];
    unsigned count = 0;
    struct dirent *entry;
    while ((entry = readdir(dir))) {
        const char *name = entry->d_name;
        struct stat st;
        if (!CrashName147(name,suffix) || strlen(name) >= sizeof(newest[0]) ||
            fstatat(fd,name,&st,AT_SYMLINK_NOFOLLOW) || !S_ISREG(st.st_mode)) continue;
        if (count < 20) {
            strcpy(newest[count++],name);
            continue;
        }
        unsigned first = 0;
        for (unsigned i = 1; i < count; ++i)
            if (strcmp(newest[i],newest[first]) < 0) first = i;
        if (strcmp(newest[first],name) < 0) {
            unlinkat(fd,newest[first],0);
            strcpy(newest[first],name);
        } else {
            unlinkat(fd,name,0);
        }
    }
    closedir(dir);
}
#endif
