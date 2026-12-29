/* Compile one map with the engine VM. A missing native is a stop, never a
   fabricated result that lets the script proceed down the wrong branch. */
#include "probe.h"
#include "mission.h"
#include <setjmp.h>
#include <stdarg.h>

extern void Scr_Init(void);
extern void Scr_InitSystem(int);
extern void Scr_BeginLoadScripts(void);
extern unsigned int Scr_LoadScript(const char *);
extern scr_func_t Scr_GetFunctionHandle(const char *, const char *);
extern scr_thread_t Scr_ExecThread(scr_func_t, unsigned int);

scrVarPub_t scrVarPub;
scrCompilePub_t scrCompilePub;
scrParserPub_t scrParserPub;
scrAnimPub_t scrAnimPub;
scrMemTreePub_t scrMemTreePub;
scrVmPub_t scrVmPub;
#define STORAGE(name) unsigned char name[sizeof(name##_t)] __attribute__((aligned(16)))
STORAGE(scrMemTreeGlob);
STORAGE(scrStringGlob);
STORAGE(scrVmGlob);
STORAGE(scrCompileGlob);
unsigned char scrVarGlob[1048608] __attribute__((aligned(16)));
void *const imp_scrVarPub = &scrVarPub;
void *imp_scrVmPub = &scrVmPub, *imp_scrCompilePub = &scrCompilePub;
void *imp_scrParserPub = &scrParserPub, *imp_scrAnimPub = &scrAnimPub;
void *imp_scrCompileGlob = scrCompileGlob;
scr_classStruct_t g_classMap[5];
jmp_buf g_script_error[33];
int g_script_error_level, yy_init = 1, currentPos, cod2_native_trace_enabled;
char g_EndPos, ch_buf[0x4002];
static void Location(const char *pos);
static const char *types[24] = {"undefined", "object", "string", "localized string", "vector", "float", "int"};
void *imp_var_typename = types;

static jmp_buf boundary;
static SpMission *live;

_Noreturn void Stop(const char *reason)
{
    if (scrVmPub.function_frame) Location(scrVmPub.function_frame->fs.pos);
    printf("stopped %s\n", reason);
    if (live) {
        live->stop = reason;
        longjmp(boundary, 1);
    }
    longjmp(boundary, 2);
}

_Noreturn void Failure(const char *stage, unsigned int offset)
{
    MissionStats();
    printf("failed %s %s %u\n", stage, scrParserPub.scriptfilename ? scrParserPub.scriptfilename : "-", offset);
    longjmp(boundary, 2);
}

void CompileError(unsigned int pos, const char *fmt, ...) { Failure("compile", pos); }
void CompileError2(const char *pos, const char *fmt, ...) { Failure("link", 0); }
void RuntimeError(const char *pos, unsigned int n, const char *msg, const char *dialog) { Location(pos); fprintf(stderr, "VM: %s\n", msg); Failure("runtime", n); }
void Com_Error(errorParm_t code, const char *fmt, ...) { Failure("engine", code); }
void Com_Printf(const char *fmt, ...) {}
void Com_DPrintf(const char *fmt, ...) {}
int Com_sprintf(char *buf, int size, const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    int ret = vsnprintf(buf, size, fmt, ap);
    va_end(ap);
    return ret;
}
char *va(const char *fmt, ...)
{
    static char text[4096];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(text, sizeof(text), fmt, ap);
    va_end(ap);
    return text;
}

static char program[16 << 20] __attribute__((aligned(16)));
static byte parser[32 << 20] __attribute__((aligned(16)));
static size_t used;
void *Z_MallocInternal(int size)
{
    void *p = size >= 0 ? calloc(1, size ? size : 1) : NULL;
    if (!p)
        Failure("allocation", 0);
    return p;
}
void *Z_TryMallocInternal(int size) { return Z_MallocInternal(size); }
void *Z_VirtualAllocInternal(int size) { return Z_MallocInternal(size); }
void Z_VirtualFreeInternal(void *p) { free(p); }
void Z_FreeInternal(void *p) { free(p); }
void *Hunk_AllocInternal(int size) { return Z_MallocInternal(size); }
void *Hunk_AllocateTempMemoryHighInternal(int size)
{
    size_t bytes = ((size_t)size + 15) & ~(size_t)15;
    if (size < 0 || bytes > sizeof(parser) - used)
        Failure("parse-space", 0);
    used += bytes;
    return parser + used - bytes;
}
void Hunk_ClearTempMemoryHigh(void) { memset(parser, 0, used); used = 0; }
void *Hunk_ReallocateTempMemoryInternal(int size)
{
    if ((unsigned)size > sizeof(program))
        Failure("code-space", 0);
    return program;
}
void *Hunk_AllocLowInternal(int size) { return Hunk_ReallocateTempMemoryInternal(size); }
int Hunk_SetMark(void) { return 0; }
void Scr_InitOpcodeLookup(void) {}

void AddThreadStartOpcodePos(unsigned int pos) {}
void Scr_PrintPrevCodePos(print_msg_type_t type, const char *pos, unsigned int index) {}
int Scr_GetSourceBuffer(const char *pos) { return 0; }
void dbg_end_probe(int probe) {}
void Scr_ResetAnimRefs(void) {}
void Scr_UsingTree(const char *name, unsigned int pos)
{
    scrAnimPub.animTreeIndex = 1;
    puts("needs animation-tree");
}
void Scr_EmitAnimation(char *pos, unsigned int name, unsigned int src)
{
    memset(pos, 0, 4);
}
XAnim *Scr_GetAnims(int index) { Stop("animation"); return NULL; }
const char *XAnimGetAnimDebugName(const XAnim *anims, unsigned int index) { return ""; }
/* An in-memory catalogue from the driver. Includes are linked by the
   compiler. Never intercept an imported script function as a native. */
static struct { char file[128]; char *text; } sources[2048];
static char imports[4096][128];
static unsigned files, symbols;

static struct { int offset; unsigned pos; const char *source; } locations[524288];
static unsigned locationCount;

void AddOpcodePos(unsigned int pos, int type)
{
    if (locationCount < 524288 && pos < (4u << 20) && scrParserPub.sourceBuf) {
        locations[locationCount].offset = currentPos;
        locations[locationCount].pos = pos;
        locations[locationCount++].source = scrParserPub.sourceBuf;
    }
}
void RemoveOpcodePos(void) { if (locationCount) --locationCount; }
static void Location(const char *pos)
{
    for (unsigned j = locationCount; j; --j) {
        if (locations[j-1].offset > pos - program)
            continue;
        for (unsigned i = 0; i < files; i++) {
            if (locations[j-1].source != sources[i].text)
                continue;
            unsigned line = 1;
            for (unsigned k = 0; k < locations[j-1].pos && sources[i].text[k]; ++k)
                line += sources[i].text[k] == '\n';
            fprintf(stderr, "%s:%u ", sources[i].file, line);
            return;
        }
    }
}

static void ReadSources(void)
{
    char line[256];
    size_t total = 0;
    while (fgets(line, sizeof(line), stdin)) {
        unsigned length;
        if (!strcmp(line, "end\n"))
            return;
        char kind[16], key[128], model[128];
        int group, clip, maximum, initial;
        if (sscanf(line, "weapon %47[a-zA-Z0-9_-] %d %d %d %d", key, &group, &clip, &maximum, &initial) == 5) {
            MissionWeapon(key, group, clip, maximum, initial);
            continue;
        }
        if (sscanf(line, "tag %127s %127s", model, key) == 2) {
            MissionTag(model, key);
            continue;
        }
        if (sscanf(line, "field %15s %127s", kind, key) == 2) {
            MissionField(kind, key);
            continue;
        }
        if (sscanf(line, "entities %u", &length) == 1) {
            MissionRead(length);
            continue;
        }
        if (symbols < 4096 && sscanf(line, "symbol %127[a-zA-Z0-9_]", imports[symbols]) == 1) {
            symbols++;
            continue;
        }
        if (files >= 2048 || sscanf(line, "file %127[a-zA-Z0-9_./-] %u", sources[files].file, &length) != 2 ||
            length > (4 << 20) || (total += length) > (32 << 20))
            Failure("catalogue", files);
        sources[files].text = Z_MallocInternal(length + 2);
        if (fread(sources[files].text, 1, length, stdin) != length)
            Failure("source", files);
        files++;
    }
    Failure("input", 0);
}

char *Scr_AddSourceBuffer(const char *name, const char *file, const char *pos, unsigned char archive)
{
    for (unsigned i = 0; i < files; i++) {
        if (!strcmp(file, sources[i].file)) {
            printf("loaded %s\n", file);
            scrParserPub.sourceBuf = sources[i].text;
            return sources[i].text;
        }
    }
    printf("missing %s\n", file);
    return NULL;
}

/* Each VM binding needs its own address to identify the first call reached
   at run time, even when many functions are referenced but never executed. */
static char native[1024][144];
static unsigned count;
#define SLOT(i) static void Fn##i(void) { Stop(native[i]); } \
                static void Method##i(scr_entref_t ref) { Stop(native[i]); }
#include "slots.inc"
#undef SLOT
#define SLOT(i) (BuiltinFunction)Fn##i,
static BuiltinFunction functions[] = {
#include "slots.inc"
};
#undef SLOT
#define SLOT(i) (BuiltinMethod)Method##i,
static BuiltinMethod methods[] = {
#include "slots.inc"
};
#undef SLOT

static int Bind(const char *kind, const char *name, int *type)
{
    *type = 0;
    for (unsigned i = 0; i < symbols; ++i)
        if (!strcmp(name, imports[i]))
            return -1;
    if (count >= 1024)
        Failure("bindings", count);
    snprintf(native[count], sizeof(native[count]), "%s %s", kind, name);
    printf("needs %s\n", native[count]);
    return count++;
}
BuiltinFunction Scr_GetFunction(const char **name, int *type)
{
    int slot = Bind("function", *name, type);
    BuiltinFunction fn = MissionFunction(*name);
    return slot < 0 ? NULL : fn ? fn : functions[slot];
}
BuiltinMethod Scr_GetMethod(const char **name, int *type)
{
    int slot = Bind("method", *name, type);
    BuiltinMethod fn = MissionMethod(*name);
    return slot < 0 ? NULL : fn ? fn : methods[slot];
}

SpMission *SpMissionStart(const char *script)
{
    if (live)
        return NULL;
    int result = setjmp(boundary);
    if (result)
        return result == 1 ? live : NULL;
    setvbuf(stdout, NULL, _IOLBF, 0);
    MissionInit(script + (strncmp(script, "maps/", 5) ? 0 : 5));
    ReadSources();
    Scr_Init();
    Scr_InitSystem(1);
    Scr_BeginLoadScripts();
    MissionBind();
    if (!Scr_LoadScript(script))
        Failure("map-script", 0);
    scrVarPub.endScriptBuffer = program + currentPos;
    scrCompilePub.script_loading = 0;
    scr_func_t entry = Scr_GetFunctionHandle(script, "main");
    if (!entry)
        Failure("entry", 0);
    puts("compiled");
    live = MissionPrepare();
    MissionRun(entry);
    return live;
}

int SpMissionTick(SpHost *host)
{
    if (!live || host != live->world->host)
        return 0;
    if (live->stop)
        return 1;
    int result = setjmp(boundary);
    return result ? result == 1 : MissionTick(host);
}

static int SweepTick(SpHost *host)
{
    return SpWorldTick(live->world, 0, NULL) && SpMissionTick(host);
}

int SpMissionSweep(const char *script)
{
    if (!SpMissionStart(script))
        return 2;
    SpHost *host = live->world->host;
    while (!live->stop && MissionPending() && host->state.tick < 100)
        if (!SpAdvance(host, SP_TICK_MS, SweepTick, NULL, NULL))
            return 2;
    MissionStats();
    if (!live->stop)
        puts(MissionWaiting() ? "waiting" : "returned");
    SpMissionFinish();
    return 0;
}
