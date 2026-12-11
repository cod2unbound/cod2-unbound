/* Included by src/PC/universal/com_files.c in the browser build (COD2_HOSTED). */
/* A reload may terminate the engine between any two config lines. Publish the
 * completed file with one same-directory rename, including on OPFS. */
qboolean FS_WriteConfigAtomically(const char *filename, void (*writeConfig)(fileHandle_t))
{
    char path[280], temporary[300];
    FS_BuildOSPath(fs_homepath->current.string, fs_gamedir, filename, path);
    if (FS_CreatePath(path))
        return 0;
    snprintf(temporary, sizeof(temporary), "%s.tmp.XXXXXX", path);
    fileHandle_t handle = FS_HandleForFile(0);
    int fd = mkstemp(temporary);
    if (fd < 0)
        return 0;
    FILE *stream = fdopen(fd, "wb");
    if (!stream) {
        close(fd);
        remove(temporary);
        return 0;
    }
    fileHandleData_t *entry = &fsh[handle];
    entry->handleFiles.file.o = stream;
    I_strncpyz(entry->name, filename, sizeof(entry->name));
    writeConfig(handle);
    int failed = ferror(stream);
    if (FS_FileClose(stream))
        failed = 1;
    Com_Memset(entry, 0, sizeof(*entry));
    if (failed || rename(temporary, path)) {
        remove(temporary);
        return 0;
    }
    return 1;
}
