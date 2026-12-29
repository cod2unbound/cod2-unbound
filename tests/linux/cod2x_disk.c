/* Route only this test binary's system reads to the fixture under cwd.
 * No runtime override exists in the engine. */
#include <assert.h>
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <sys/sysmacros.h>
#include <unistd.h>

static const char *fixture(const char *path)
{
    if (!strncmp(path, "/sys/", 5) || !strncmp(path, "/proc/", 6) ||
        !strncmp(path, "/etc/", 5) || !strncmp(path, "/run/", 5))
        return path + 1;
    return path; /* Already resolved inside the fixture. */
}

static FILE *test_open(const char *path, const char *mode) { return fopen(fixture(path), mode); }
static DIR *test_dir(const char *path) { return opendir(fixture(path)); }
static char *test_real(const char *path, char *out) { return realpath(fixture(path), out); }

static int test_stat(const char *path, struct stat *out)
{
    memset(out, 0, sizeof(*out));
    if (!strcmp(path, "/")) {
        out->st_dev = makedev(0, 40);
        return 0;
    }
    if (!strcmp(path, "/dev/mapper/root volume") || !strcmp(path, "/dev/sda2")) {
        out->st_mode = S_IFBLK;
        out->st_rdev = makedev(8, 2);
        return 0;
    }
    return -1;
}

static int test_volume(const char *path, struct statvfs *out)
{
    assert(!strcmp(path, "/"));
    out->f_fsid = 314;
    return 0;
}

#define fopen test_open
#define opendir test_dir
#define realpath test_real
#define stat(path, out) test_stat(path, out)
#define statvfs(path, out) test_volume(path, out)
#include "PC/qcommon/cod2x_identity.c"

int main(int argc, char **argv)
{
    char values[COD2X_MACHINE_VALUES][COD2X_MACHINE_TEXT] = {0};
    char actual[33], expected[33], again[33];
    assert(argc == 4);
    assert(Cod2x_ReadMachine(values));
    int accepted = Cod2x_ReadMachineHwid(actual);
    assert(Cod2x_LiveSystem() == atoi(argv[3]));
    if (!strcmp(argv[1], "refuse")) {
        assert(!accepted && !actual[0]);
    } else {
        strcpy(values[COD2X_DISK_MODEL], argv[1]);
        strcpy(values[COD2X_DISK_SERIAL], argv[2]);
        assert(Cod2x_HwidFromMachine(values, 0, expected));
        assert(accepted && !strcmp(actual, expected));
        assert(Cod2x_ReadMachineHwid(again) && !strcmp(actual, again));
    }
}
