/* Each instance gets a private WasmFS copy. Wait for the browser transaction
   before acknowledging a checkpoint to the running script. Only the game
   pthread waits. The page can continue servicing IndexedDB and SDL. */
static int Store(SaveDir *dir, const SpBuffer *file, int rotate)
{
    char temp[PATH_MAX], current[PATH_MAX];
    Leaf(dir, TEMP, temp);
    Leaf(dir, CURRENT, current);
    FILE *f = fopen(temp, "wb");
    if (!f) return 0;
    int ok = fwrite(file->data, 1, file->size, f) == file->size;
    if (fclose(f) || !ok) return 0;
    /* Direct checks have their own volatile run directory. */
    if (strcmp(dir->path,"/campaign/campaign-local")) return !rename(temp,current);
    int result = 0;
    MAIN_THREAD_EM_ASM({
        const signal = $0;
        const bytes = new Uint8Array(HEAPU8.subarray($1, $1 + $2));
        function done(value) {
            Atomics.store(HEAP32, signal >> 2, value);
            Atomics.notify(HEAP32, signal >> 2);
        }
        Module['publish'](bytes, !!$3).then(() => done(1), () => done(-1));
    }, &result, file->data, file->size, rotate);
    return EM_ASM_INT({
        Atomics.wait(HEAP32, $0 >> 2, 0);
        return Atomics.load(HEAP32, $0 >> 2) === 1;
    }, &result) && !rename(temp, current);
}
