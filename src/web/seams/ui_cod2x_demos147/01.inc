    /* The virtual filesystem has a single writer on the UI thread. */
    FILE *claim = FS_FileOpen(dest, "wbx");
    if (claim) {
        fclose(claim);
        if (!rename(e->path, dest))
            return NULL;
        remove(dest);
    }
