    /* The virtual filesystem has a single writer on the UI thread. */
    FILE *claim = FS_FileOpen(to, "wbx");
    if (claim) {
        fclose(claim);
        if (!rename(from, to))
            return 1;
        remove(to);
    }
    return 0;
