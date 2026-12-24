/* See script_log.py. A host for the whole script engine that prints what a
 * script sees: every value with its exact bits, every error, every frame. */
#define main Log_UnusedCallbackTests /* the included host has a main of its own */
#include "common_types.h"
#if defined(__EMSCRIPTEN__)
/* The engine declares jmp_buf itself here, so <setjmp.h> cannot be included. */
#define _SETJMP_H
extern int setjmp(jmp_buf place) __attribute__((returns_twice));
extern void longjmp(jmp_buf place, int value) __attribute__((noreturn));
#endif
#define g_classMap Log_UnusedClassMap /* the real one is in scr_variable.c */
#define Scr_GetFunction Log_UnusedGetFunction
#define Scr_GetMethod Log_UnusedGetMethod
#define RuntimeError Log_UnusedRuntimeError
#define Scr_SetObjectField Log_UnusedSetObjectField
#define Scr_GetObjectField Log_UnusedGetObjectField
#define Scr_AddSourceBuffer Log_UnusedAddSourceBuffer
#define CompileError Log_UnusedCompileError
#define Scr_UsingTree Log_UnusedUsingTree
#define Scr_EmitAnimation Log_UnusedEmitAnimation
#define CompileError2 Log_UnusedCompileError2
#define Hunk_AllocateTempMemoryHighInternal Log_UnusedAllocateTemp
#define Hunk_ClearTempMemoryHigh Log_UnusedClearTemp
#include "../cod2x/stop_gametype_vm.c"
#undef main
#undef Scr_GetFunction
#undef Scr_GetMethod
#undef RuntimeError
#undef Scr_SetObjectField
#undef Scr_GetObjectField
#undef Scr_AddSourceBuffer
#undef CompileError
#undef Scr_UsingTree
#undef Scr_EmitAnimation
#undef CompileError2
#undef Hunk_AllocateTempMemoryHighInternal
#undef Hunk_ClearTempMemoryHigh
#include <math.h>
#include <pthread.h>
#include <time.h>
#include "script_log_text.h" /* the script itself */

#if defined(__EMSCRIPTEN__)
/* The scanner's variables, which the browser build keeps in src/blobs/bss.c. */
int yychar, yynerrs, yyleng, yy_n_chars, yy_start, yy_did_buffer_switch_on_eof;
stype_t yylval;
FILE *yyin, *yyout;
char *yytext, *yy_c_buf_p, *yy_last_accepting_cpos, yy_hold_char;
sval_t yaccResult, g_dummyVal;
unsigned int g_out_pos, g_sourcePos;
unsigned char g_parse_user;
YY_BUFFER_STATE yy_current_buffer;
yy_state_type yy_last_accepting_state;
#endif

extern void Scr_ParamError(unsigned int index, const char *error);
extern void Scr_AddFloat(float value);
extern void Scr_AddVector(const float *value);
extern void Scr_AddUndefined(void);
extern void Scr_AddStruct(void);
extern void Scr_AddEntityNum(int entnum, int classnum);
extern void Scr_MakeArray(void);
extern void Scr_AddArray(void);
extern void Scr_NotifyNum(int entnum, int classnum, unsigned int stringValue, unsigned int paramcount);
extern float Scr_GetFloat(unsigned int index);
extern void Scr_GetVector(unsigned int index, float *value);
extern const char *Scr_GetIString(unsigned int index);
extern const char *Scr_GetTypeName(unsigned int index);
extern struct scr_entref_t Scr_GetEntityRef(unsigned int index);
extern void Scr_SetClassMap(int classnum);
extern void Scr_AddClassField(int classnum, const char *name, unsigned int offset);
extern unsigned int Scr_GetEntityId(int entnum, int classnum);
extern void AddRefToObject(unsigned int id);
extern unsigned int SL_GetString(const char *text, unsigned int user);
extern void Scr_AllocGameVariable(void);
extern void Scr_IncTime(void);
extern void Scr_RunCurrentThreads(void);
extern void Scr_InitClassMap(void);

static const char *sourceText = scriptLogText;
/* A long script needs more pieces than the included host counts. */
static long long pieces[1 << 21];
static size_t piecesUsed;
void *Hunk_AllocateTempMemoryHighInternal(int size)
{
    size_t need = ((size_t)size + 15) / 16 * 2;
    assert(piecesUsed + need <= sizeof pieces / sizeof *pieces);
    void *piece = pieces + piecesUsed;
    piecesUsed += need;
    return memset(piece, 0, need * sizeof *pieces);
}
void Hunk_ClearTempMemoryHigh(void) { piecesUsed = 0; }
static int quiet, frame, developer;
static scr_func_t depthHandle;

/* ---- what is compared: values, errors, instructions ---- */

static unsigned int traceHash = 2166136261u, traceCountAll, seen[0x90];
void Host_Opcode(unsigned int opcode)
{
    if (quiet) return;
    seen[opcode & 0x7f | (opcode & 0x80)]++;
    traceHash = (traceHash ^ opcode) * 16777619u;
    traceCountAll++;
}

static unsigned int FloatBits(float value) { unsigned int bits; memcpy(&bits, &value, 4); return bits; }

static void Log(void)
{
    unsigned int count = Scr_GetNumParam();
    if (quiet) return;
    printf("%d:", frame);
    for (unsigned int i = 0; i < count; ++i) {
        float v[3];
        switch (Scr_GetType(i)) {
        case 2: {
            const char *text = Scr_GetString(i);
            printf(strlen(text) > 200 ? " \"%.60s...\"" : " \"%s\"", text);
            break;
        }
        case 3: printf(" &\"%s\"", Scr_GetIString(i)); break;
        case 4:
            Scr_GetVector(i, v);
            printf(" (%g, %g, %g)[%08x %08x %08x]", v[0], v[1], v[2], FloatBits(v[0]), FloatBits(v[1]), FloatBits(v[2]));
            break;
        case 5: printf(" %g[%08x]", Scr_GetFloat(i), FloatBits(Scr_GetFloat(i))); break;
        case 6: printf(" %d", Scr_GetInt(i)); break;
        case 0: printf(" undefined"); break;
        default: printf(" <%s>", Scr_GetTypeName(i)); break;
        }
    }
    putchar('\n');
}

void RuntimeError(const char *pos, unsigned int index, const char *message, const char *dialog)
{
    if (quiet) return;
    printf("%d: ERROR at %d, operand %d: %s%s%s\n", frame, (int)(pos - bytecode), (int)index, message ? message : "(none)",
           dialog ? " / " : "", dialog ? dialog : "");
}

static void CompileFailed(const char *format, va_list list)
{
    printf("compile error: ");
    vprintf(format, list);
    putchar('\n');
    fflush(stdout);
    exit(0);
}
void CompileError(unsigned int pos, const char *format, ...)
{
    int line = 1;
    for (unsigned int i = 0; i < pos && scrParserPub.sourceBuf[i]; ++i) line += scrParserPub.sourceBuf[i] == '\n';
    printf("line %d, ", line);
    va_list list; va_start(list, format); CompileFailed(format, list);
}
void CompileError2(const char *pos, const char *format, ...)
{
    va_list list; (void)pos; va_start(list, format); CompileFailed(format, list);
}

char *Scr_AddSourceBuffer(const char *filename, const char *ext, const char *code, unsigned char flag)
{
    (void)ext; (void)code; (void)flag;
    scrParserPub.sourceBuf = !strcmp(filename, "other") ? "outside(n) { return n + 1000; }" : sourceText;
    return (char *)scrParserPub.sourceBuf;
}

/* An animation is a number of the tree and one of the animation in it. */
void Scr_UsingTree(const char *filename, unsigned int pos) { (void)filename; (void)pos; scrAnimPub.animTreeIndex = 3; }
void Scr_EmitAnimation(char *pos, unsigned int name, unsigned int source)
{
    (void)name; (void)source;
    memcpy(pos, &(int){0x30007}, 4);
}

/* ---- an entity with fields of every kind ---- */

enum { COUNT, LABEL, ORIGIN, PARTS, FIXED };
static int entityCount = 0;
static char entityLabel[64] = "none";
static vec3_t entityOrigin;
void Scr_GetObjectField(unsigned int classnum, int entnum, int offset)
{
    (void)classnum; (void)entnum;
    switch (offset) {
    case COUNT: Scr_AddInt(entityCount); break;
    case LABEL: Scr_AddString(entityLabel); break;
    case ORIGIN: Scr_AddVector(entityOrigin); break;
    case FIXED: Scr_AddInt(77); break;
    case PARTS:
        Scr_MakeArray();
        for (int i = 0; i < 3; ++i) { Scr_AddInt(entnum * 10 + i); Scr_AddArray(); }
        break;
    }
}
int Scr_SetObjectField(unsigned int classnum, int entnum, int offset)
{
    (void)classnum; (void)entnum;
    switch (offset) {
    case COUNT: entityCount = Scr_GetInt(0); break;
    case LABEL: snprintf(entityLabel, sizeof entityLabel, "%s", Scr_GetString(0)); break;
    case ORIGIN: Scr_GetVector(0, entityOrigin); break;
    default: Scr_Error("the field cannot be set");
    }
    return 1;
}

/* ---- functions of the game ---- */

static void IsDefined(void) { Scr_AddBool(Scr_GetType(0) != 0); }
static void Entity(void) { Scr_AddEntityNum(Scr_GetInt(0), 0); }
static void GetTime(void) { Scr_AddInt(frame * 50); }
static void Fail(void) { Scr_ParamError(1, "refused by the game"); }
static void FailBig(void) { Scr_Error("refused without a parameter"); }
static void GetIntOf(void) { Scr_AddInt(Scr_GetInt(0)); }
static void GetFloatOf(void) { Scr_AddFloat(Scr_GetFloat(0)); }
static void GetStringOf(void) { Scr_AddString(Scr_GetString(0)); }
static void GetVectorOf(void) { vec3_t v; Scr_GetVector(0, v); Scr_AddVector(v); }
static void GetEntOf(void) { Scr_AddInt(Scr_GetEntityRef(0).entnum); }
static void Half(void) { Scr_MakeArray(); Scr_AddString("half"); Scr_AddArray(); Scr_Error("refused with half a result"); }
static void Plain(void) { Log(); }
static void Sorted(void)
{
    Scr_MakeArray();
    Scr_AddInt(1); Scr_AddArray();
    Scr_AddString("two"); Scr_AddArray();
    Scr_AddFloat(3.5f); Scr_AddArray();
}
static void Nested(void)
{
    int depth = Scr_GetInt(0);
    Scr_AddInt(depth);
    Scr_FreeThread(Scr_ExecThread(depthHandle, 1));
    Scr_AddInt(depth);
}
static void HostNotify(void)
{
    int number = Scr_GetInt(0);
    Scr_AddString("text of the game");
    Scr_AddInt(12);
    Scr_NotifyNum(number, 0, SL_GetString("host", 0), 2);
}
BuiltinFunction Scr_GetFunction(const char **name, int *type)
{
    static const struct { const char *name; BuiltinFunction call; } list[] = {
        {"log", Log}, {"isdefined", IsDefined}, {"entity", Entity}, {"gettime", GetTime}, {"fail", Fail},
        {"failbig", FailBig}, {"getint", GetIntOf}, {"getfloat", GetFloatOf}, {"getstring", GetStringOf},
        {"getvector", GetVectorOf}, {"getent", GetEntOf}, {"half", Half}, {"sorted", Sorted}, {"nested", Nested},
        {"hostnotify", HostNotify}, {"spawnstruct", Scr_AddStruct}, {"b0", Plain}, {"b", Plain},
    };
    *type = 0;
    for (unsigned int i = 0; i < sizeof list / sizeof *list; ++i)
        if (!strcmp(*name, list[i].name)) return list[i].call;
    return NULL;
}
static void Method(scr_entref_t ent)
{
    if (!quiet) printf("%d: on %d.%d\n", frame, ent.entnum, ent.classnum);
    Log();
    Scr_AddInt(ent.entnum + Scr_GetNumParam());
}
static void FailMethod(scr_entref_t ent) { (void)ent; Scr_ParamError(1, "refused by the entity"); }
BuiltinMethod Scr_GetMethod(const char **name, int *type)
{
    *type = 0;
    if (!strcmp(*name, "method") || !strcmp(*name, "method0")) return (BuiltinMethod)Method;
    if (!strcmp(*name, "failmethod")) return (BuiltinMethod)FailMethod;
    return NULL;
}

/* ---- running ---- */

static unsigned int AllocatedValues(void)
{
    const VariableValueInternal *values = (const VariableValueInternal *)scrVarGlob;
    unsigned int count = 0;
    for (unsigned int i = 1; i < 65534; ++i)
        count += (values[i].w.status & 0x60) != 0;
    return count;
}

static void Whole(const char *when)
{
    printf("%s: %u values, stack %d, frames %d, parameters %d %d, jump level %d\n", when, AllocatedValues(),
           (int)(scrVmPub.top - scrVmPub.stack), scrVmPub.function_count, scrVmPub.inparamcount, scrVmPub.outparamcount,
           g_script_error_level);
}

static double Now(void)
{
    struct timespec now;
    clock_gettime(CLOCK_MONOTONIC, &now);
    return now.tv_sec * 1e3 + now.tv_nsec / 1e6;
}

static void Frame(void)
{
    Scr_RunCurrentThreads();
    Scr_IncTime();
    ++frame;
}

static scr_func_t Start(void)
{
    static const char *const fields[] = {"count", "label", "origin", "parts", "fixed"};
    printed[0] = 0;
    Scr_Init(); Scr_Settings(developer, developer, 0); Scr_InitSystem(1); Scr_AllocGameVariable(); Scr_BeginLoadScripts();
    Scr_SetClassMap(0);
    for (unsigned int i = 0; i < 5; ++i) Scr_AddClassField(0, fields[i], i);
    if (!Scr_LoadScript("log")) { puts("not loaded"); exit(1); }
    scrCompilePub.programLen = emitted;
    scrVarPub.endScriptBuffer = bytecode + emitted;
    scrCompilePub.script_loading = 0;
    if (!developer) Scr_Settings(0, 0, 0);
    return Scr_GetFunctionHandle("log", "main");
}

static void Script(void)
{
    scr_func_t handle = Start();
    unsigned int bytes = 2166136261u;
    AddRefToObject(Scr_GetEntityId(17, 0)); /* the game holds its entities */
    AddRefToObject(Scr_GetEntityId(18, 0));
    depthHandle = Scr_GetFunctionHandle("log", "depth");
    for (int i = 0; i < emitted; ++i) bytes = (bytes ^ (unsigned char)bytecode[i]) * 16777619u;
    (void)bytes; /* texts are numbered alike, but the call targets differ in width */
    printf("program: %d bytes\n", emitted);
    Whole("start");
    Scr_FreeThread(Scr_ExecThread(handle, 0));
    for (int i = 0; i < 100; ++i) Frame();
    Whole("after 100 frames");
    printf("instructions: %u, order %08x\n", traceCountAll, traceHash);
    printf("not run:");
    for (unsigned int i = 0; i < 0x87; ++i) if (!seen[i]) printf(" %02x", i);
    putchar('\n');
    quiet = 1; /* how far an endless loop gets is the machine's affair */
    double before = Now();
    Scr_FreeThread(Scr_ExecThread(Scr_GetFunctionHandle("log", "endless"), 0));
    quiet = 0;
    printf("endless loop: %s\n%s", Now() - before < 10000 ? "ended" : "too late", printed);
    Whole("end");
}

/* A server with developer scripts on also runs the blocks for developers. */
static void Developer(void)
{
    developer = 1;
    Start();
    Scr_FreeThread(Scr_ExecThread(Scr_GetFunctionHandle("log", "developer"), 0));
    printf("measured parts: %u begun, %u ended\n", seen[0x85], seen[0x86]);
}

static void Load(void)
{
    enum { FRAMES = 3000 };
    static double times[FRAMES];
    double total = 0, worst = 0;
    Start();
    quiet = 1;
    Scr_AddInt(64);
    Scr_FreeThread(Scr_ExecThread(Scr_GetFunctionHandle("log", "load"), 1));
    for (int i = 0; i < 200; ++i) Frame();
    for (int i = 0; i < FRAMES; ++i) { double before = Now(); Frame(); times[i] = Now() - before; total += times[i]; }
    for (int i = 0; i < FRAMES; ++i) if (times[i] > worst) worst = times[i];
    fprintf(stderr, "scripts of 64 players: %.4f ms a frame, slowest %.3f\n", total / FRAMES, worst);
}

int main(int argc, char **argv)
{
    if (argc == 2 && !strcmp(argv[1], "load")) { Load(); return 0; }
    if (argc == 2 && !strcmp(argv[1], "developer")) { Developer(); return 0; }
    if (argc == 3) sourceText = argv[2];
    if (argc == 3) { Start(); puts("compiled"); return 0; }
    Script();
    return 0;
}
