/* Included by the sysfs identity reader. Only look up block devices tied
 * to the root mount. Never guess from /home, /boot or the first disk. */
#ifndef LINUX_COD2X_DISK_H
#define LINUX_COD2X_DISK_H

typedef struct {
    dev_t device;
    char type[32];
    char source[PATH_MAX];
    int live;
} SystemMount;

/* A mountinfo path is one field, with whitespace and backslashes in octal. */
static void DecodeSource(char *path)
{
    char *to = path;
    while (*path) {
        if (*path == '\\' && strspn(path + 1, "01234567") >= 3) {
            *to++ = (char)((path[1] - '0') * 64 + (path[2] - '0') * 8 + path[3] - '0');
            path += 4;
        } else {
            *to++ = *path++;
        }
    }
    *to = 0;
}

static int ReadSystemMount(SystemMount *root)
{
    FILE *file = fopen("/proc/self/mountinfo", "r");
    SystemMount sysroot = {0};
    char *line = NULL;
    size_t size = 0;
    if (!file)
        return 0;
    while (getline(&line, &size, file) >= 0) {
        unsigned int maj, min;
        char target[16], type[32], *split = strstr(line, " - ");
        int start = 0;
        if (!split || sscanf(line, "%*u %*u %u:%u %*s %15s", &maj, &min, target) != 3 ||
            (strcmp(target, "/") && strcmp(target, "/sysroot")) ||
            sscanf(split + 3, "%31s %n", type, &start) != 1 || start <= (int)strlen(type))
            continue;
        char *source = split + 3 + start;
        size_t length = strcspn(source, " \n");
        if (!length || length >= PATH_MAX || source[length] != ' ')
            continue;
        SystemMount *mount = !strcmp(target, "/") ? root : &sysroot;
        mount->device = makedev(maj, min);
        strcpy(mount->type, type);
        memcpy(mount->source, source, length);
        mount->source[length] = 0;
        DecodeSource(mount->source);
        const char *options = source + length + 1;
        mount->live = (!strcmp(type, "overlay") || !strcmp(type, "overlayfs")) &&
            (!strcmp(mount->source, "/cow") || strstr(options, "upperdir=/cow/") ||
             strstr(options, "lowerdir=/rofs") || strstr(options, "lowerdir=/run/live/") ||
             strstr(options, "upperdir=/run/initramfs/live/"));
    }
    free(line);
    fclose(file);
    /* Immutable installations keep their backing root mounted here.
     * An arbitrary overlay (including a container) is not evidence of live media. */
    if (!root->live && sysroot.type[0] &&
        (!strcmp(root->type, "overlay") || !strcmp(root->type, "overlayfs") ||
         !strcmp(root->type, "composefs") || !strcmp(root->type, "erofs")))
        *root = sysroot;
    return root->type[0] != 0;
}

/* ZFS mounts name a dataset, not a block device. Match the kernel's
 * active pool GUID against block metadata from udev. On a mirror use
 * the smallest persistent member GUID, independent of discovery order. */
static int PoolDevice(const char *dataset, dev_t *device)
{
    char path[PATH_MAX], guid[COD2X_MACHINE_TEXT], line[512];
    size_t length = strcspn(dataset, "/");
    if (!length || length > 255 || dataset[0] == '.')
        return 0;
    snprintf(path, sizeof(path), "/proc/spl/kstat/zfs/%.*s/guid", (int)length, dataset);
    Cod2x_FileText(path, guid);
    if (!guid[0] || strspn(guid, "0123456789") != strlen(guid))
        return 0;
    DIR *blocks = opendir("/sys/dev/block");
    if (!blocks)
        return 0;
    struct dirent *entry;
    unsigned long long best = 0;
    while ((entry = readdir(blocks))) {
        unsigned int maj, min;
        char extra;
        if (sscanf(entry->d_name, "%u:%u%c", &maj, &min, &extra) != 2)
            continue;
        snprintf(path, sizeof(path), "/run/udev/data/b%u:%u", maj, min);
        FILE *file = fopen(path, "r");
        if (!file)
            continue;
        int member = 0, match = 0;
        unsigned long long id = 0;
        while (fgets(line, sizeof(line), file)) {
            line[strcspn(line, "\n")] = 0;
            if (!strcmp(line, "E:ID_FS_TYPE=zfs_member"))
                member = 1;
            if (!strncmp(line, "E:ID_FS_UUID=", 13))
                match = !strcmp(line + 13, guid);
            if (!strncmp(line, "E:ID_FS_UUID_SUB=", 17) && !line[17 + strspn(line + 17, "0123456789")])
                id = strtoull(line + 17, NULL, 10);
        }
        fclose(file);
        if (member && match && id && (!best || id < best)) {
            best = id;
            *device = makedev(maj, min);
        }
    }
    closedir(blocks);
    return best != 0;
}

static int MountedDevice(const SystemMount *root, dev_t *device)
{
    struct stat status;
    if (!strcmp(root->type, "zfs"))
        return PoolDevice(root->source, device);
    if (major(root->device)) {
        *device = root->device;
        return 1;
    }
    /* btrfs subvolumes have anonymous device numbers. The kernel
     * supplies the block source, even for nested subvolumes. */
    if (!strcmp(root->type, "btrfs") && !strncmp(root->source, "/dev/", 5)) {
        if (!stat(root->source, &status) && S_ISBLK(status.st_mode)) {
            *device = status.st_rdev;
            return 1;
        }
        /* The sandbox may expose sysfs without the corresponding /dev node. */
        const char *name = root->source + 5;
        if (*name && *name != '.' && !strchr(name, '/') && strlen(name) <= NAME_MAX) {
            char path[PATH_MAX + 32], number[COD2X_MACHINE_TEXT], extra;
            unsigned int maj, min;
            snprintf(path, sizeof(path), "/sys/class/block/%s/dev", name);
            Cod2x_FileText(path, number);
            if (sscanf(number, "%u:%u%c", &maj, &min, &extra) == 2 && maj) {
                *device = makedev(maj, min);
                return 1;
            }
        }
    }
    return 0;
}
#endif
