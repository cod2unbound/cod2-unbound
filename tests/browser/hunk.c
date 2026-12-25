/* Exercise the real wasm32 arena with heap growth, including ordinary malloc
 * traffic on both sides of the lifetime reservation. No game data required. */
#include "../../src/PC/universal/com_memory.c"
#include <assert.h>

static dvar_t setting;
static int registered;
static int eager;

int FS_LoadStack(void) { return 0; }
void Com_Printf(const char *fmt, ...) {}
void Com_Error(int code, const char *fmt, ...) { abort(); }
void Sys_OutOfMemErrorInternal(const char *file, int line) { abort(); }
void XModelPartsFree(XModelParts *p) { abort(); }
void XModelFree(XModel *p) { abort(); }
void XAnimFree(XAnimParts *p) { abort(); }
void XAnimFreeList(XAnim *p) { abort(); }
void Cmd_AddCommand(const char *name, void (*fn)())
{
    assert(!strcmp(name, "meminfo") && fn == Com_Meminfo_f);
    ++registered;
}

const dvar_t *Dvar_RegisterInt(const char *name, int value, int min, int max, unsigned short flags)
{
    assert(!strcmp(name, "com_hunkMegs") && max == 512 && flags == 0x1021);
#if COD2_CODX
    assert(value == 512 && min == 512);
#else
    assert(value == 160 && min == 1);
#endif
    setting.current.integer = value;
    return &setting;
}

/* Catch a return to the eagerly cleared allocation. */
void *VirtualAlloc(void *address, int bytes, int type, int protection)
{
    ++eager;
    return calloc(1, bytes);
}

int main(void)
{
    volatile byte *before = malloc(4096);
    assert(before);
    before[4095] = 77;
    Com_InitHunkMemory();
    assert(registered == 1 && !eager);
    assert(s_hunkData && !((uintptr_t)s_hunkData & 15));
    assert(s_hunkTotal == setting.current.integer * 1024 * 1024);
    volatile byte *base = s_hunkData;
    for (int i = 0; i < s_hunkTotal; i += 65536)
        assert(!base[i]);
    byte *low = Hunk_AllocLowInternal(48);
    byte *high = Hunk_AllocInternal(64);
    assert(low == s_hunkData && high + 64 == s_hunkData + s_hunkTotal);
    low[47] = 33;
    high[63] = 99;
    volatile byte *after = malloc(32 * 1024 * 1024);
    assert(after && (uintptr_t)after >= (uintptr_t)base + s_hunkTotal);
    after[0] = 55;
    assert(low[47] == 33 && high[63] == 99 && before[4095] == 77);
    Hunk_Clear();
    assert(Hunk_AllocLowInternal(48) == low && low[47] == 0);
    assert(Hunk_AllocInternal(64) == high && high[63] == 0);
    assert(after[0] == 55);
    free((void *)after);
    free((void *)before);
    printf("PASS %d MiB hunk, heap growth, low and high allocation, clear and reuse\n",
           setting.current.integer);
    return 0;
}
