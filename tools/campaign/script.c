/* Compile one map with the engine VM. A missing native is a stop, never a
   fabricated result that lets the script proceed down the wrong branch. */
#include "probe.h"
#include "mission.h"
#include "vehicle.h"
#include "calls_sound.h"
#include "calls_notes.h"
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
jmp_buf g_script_error[33];
int g_script_error_level, yy_init = 1, currentPos, cod2_native_trace_enabled;
char g_EndPos, ch_buf[0x4002];

static const char *types[24] = {"undefined", "object", "string", "localized string", "vector", "float", "int"};
void *imp_var_typename = types;

static jmp_buf boundary;
static SpMission *live;
static const char failed[] = "script failure";

/* Probes and sweeps are strict. A player session uses the normal
   non-developer VM policy. Each process runs one mission. */
static int playErrors;
void SpUsePlayErrors(void) { playErrors = 1; }
int MissionPlayErrors(void) { return playErrors; }

_Noreturn void Stop(const char *reason)
{
    if (scrVmPub.function_frame) MissionLocation(scrVmPub.function_frame->fs.pos);
    printf("stopped %s\n", reason);
    if (live) {
        live->stop = reason;
        longjmp(boundary, 1);
    }
    longjmp(boundary, 2);
}

static void CallSite(const char *pos)
{
    for (int i = 1; i < scrVmPub.function_count; ++i) {
        MissionLocation(scrVmPub.function_frame_start[i].fs.pos);
        fprintf(stderr, "caller %d\n", i);
    }
    MissionLocation(pos);
}

_Noreturn void Failure(const char *stage, unsigned int offset)
{
    if (scrVmPub.function_frame && !strcmp(stage,"random-limit"))
        CallSite(scrVmPub.function_frame->fs.pos);
    if (scrVmPub.function_frame && (!strcmp(stage,"assertion") || !strcmp(stage,"spawner") ||
        !strcmp(stage,"actor-health"))) MissionLocation(scrVmPub.function_frame->fs.pos);
    MissionStats();
    printf("failed %s %s %u\n", stage, scrParserPub.scriptfilename ? scrParserPub.scriptfilename : "-", offset);
    /* A failed instruction can leave the variable list midway through an
       allocation. Like Stop, prevent shutdown from walking that VM again.
       Keep the failure return so no checkpoint or transition is published. */
    if (live) live->stop = failed;
    longjmp(boundary, 2);
}

void CompileError(unsigned int pos, const char *fmt, ...) { Failure("compile", pos); }
void CompileError2(const char *pos, const char *fmt, ...) { Failure("link", 0); }
void RuntimeError(const char *pos, unsigned int n, const char *msg, const char *dialog)
{
    if (!playErrors || !live || scrVmPub.terminal_error || scrVmPub.abort_on_error) {
        CallSite(pos);
        fprintf(stderr, "VM: %s\n", msg);
        Failure("runtime", n);
    }

    /* As in scr_parser.c, return to VM_Execute. Its opcode handler
       releases the operands and supplies undefined where appropriate.
       Record each distinct error at a site once, even inside a loop.
       The interpreter reuses its message buffer. */
    typedef struct Diagnostic {
        struct Diagnostic *next;
        const char *pos;
        char message[];
    } Diagnostic;
    static Diagnostic *reported;
    for (Diagnostic *d = reported; d; d = d->next)
        if (d->pos == pos && !strcmp(d->message,msg)) return;
    Diagnostic *d = SpAlloc(live->world->host,sizeof(*d)+strlen(msg)+1);
    if (!d) Failure("allocation",0);
    d->pos = pos;
    strcpy(d->message,msg);
    d->next = reported;
    reported = d;
    CallSite(pos);
    fprintf(stderr,"VM continued at tick %u: %s\n",live->world->host->state.tick,d->message);
}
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
/* Compiler scratch is a separate static arena and does not own bytecode. */
void Hunk_ClearToMark(int mark) { Hunk_ClearTempMemoryHigh(); }
void Scr_InitOpcodeLookup(void) {}

void AddThreadStartOpcodePos(unsigned int pos) {}
void Scr_PrintPrevCodePos(print_msg_type_t type, const char *pos, unsigned int index) {}
int Scr_GetSourceBuffer(const char *pos) { return 0; }
void dbg_end_probe(int probe) {}
extern const char *SL_ConvertToString(unsigned);
extern scr_anim_t Scr_GetAnim(unsigned, XAnimTree *);
static char treeNames[256][128];
static unsigned treeCount, clips;
static SpClip library[16384];

static unsigned ClipId(const char *name)
{
    for (unsigned i = 1; i <= clips; ++i)
        if (!strcasecmp(library[i].name,name)) return i;
    if (clips == 16383 || strlen(name) >= sizeof(library[0].name))
        Failure("animation-capacity", clips);
    strcpy(library[++clips].name,name);
    return clips;
}

const SpClip *MissionNamedClip(const char *name)
{
    return library + ClipId(name);
}

const SpClip *MissionNode(unsigned arg)
{
    scr_anim_t anim = Scr_GetAnim(arg,NULL);
    if (!anim.index || anim.index > clips) Stop("animation missing-node");
    return library + anim.index;
}

const SpClip *MissionClip(unsigned arg)
{
    const SpClip *clip = MissionNode(arg);
    if (!clip->rate) {
        fprintf(stderr,"Missing clip %s\n",clip->name);
        Stop("animation missing-clip");
    }
    return clip;
}

void Scr_ResetAnimRefs(void) {}
void Scr_UsingTree(const char *name, unsigned int pos)
{
    unsigned i = 1;
    while (i <= treeCount && strcasecmp(treeNames[i],name)) ++i;
    if (i > treeCount) {
        if (i >= 256 || strlen(name) >= sizeof(treeNames[0])) Failure("animation-tree", i);
        strcpy(treeNames[++treeCount],name);
    }
    scrAnimPub.animTreeIndex = i;
    puts("needs animation-tree");
}
void Scr_EmitAnimation(char *pos, unsigned int name, unsigned int src)
{
    unsigned index = ClipId(SL_ConvertToString(name));
    unsigned packed = ((unsigned)scrAnimPub.animTreeIndex << 16) | index;
    memcpy(pos, &packed, 4);
}
/* This VM owns names and timing. A render tree lives only on the client. */
XAnim *XAnimGetAnims(const XAnimTree *tree) { Stop("animation client-tree"); }
const char *XAnimGetAnimTreeDebugName(const XAnim *anims) { return "campaign"; }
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
void MissionLocation(const char *pos)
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

static unsigned sweepTicks;
static int timeline;

static void ReadSources(const char *map)
{
    char line[512];
    size_t total = 0;
    const SpClip *previous = NULL;
    while (fgets(line, sizeof(line), stdin)) {
        unsigned length;
        if (sscanf(line,"camera %u",&length) == 1) {
            if (!previous) Failure("camera-without-clip",0);
            CallsReadCamera(previous,length);
            continue;
        }
        if (sscanf(line,"notes %u",&length) == 1) {
            if (!previous) Failure("notes-without-clip",0);
            CallsReadNotes(previous,length);
            previous = NULL;
            continue;
        }
        previous = NULL;
        if (!strcmp(line, "end\n"))
            return;
        if (!strcmp(line, "timeline\n")) {
            timeline = 1;
            continue;
        }
        if (!strncmp(line, "sweep ", 6)) {
            char end;
            if (sweepTicks || sscanf(line+6, "%u%c", &sweepTicks, &end) != 2 ||
                end != '\n' || !sweepTicks || sweepTicks > 72000)
                Failure("sweep-ticks", 0);
            continue;
        }
        if (CallsShotData(line) || CallsShockData(line) || CallsSightData(line) || CallsRumbleData(line) || CallsSoundData(line,map) || VehicleDefinition(line)) continue;
        char kind[16], key[128], model[128];
        int group, clip, maximum, initial;
        if (sscanf(line, "weapon %47[a-zA-Z0-9_-] %d %d %d %d", key, &group, &clip, &maximum, &initial) == 5) {
            MissionWeapon(key, group, clip, maximum, initial);
            continue;
        }
        if (sscanf(line,"clip %127s %d %d %d",key,&clip,&maximum,&initial) == 4) {
            if (clip < 0 || clip > 65535 || maximum <= 0 || maximum > 32767 || (unsigned)initial > 1)
                Failure("clip", clips);
            SpClip *item = library + ClipId(key);
            previous = item;
            item->frames = clip;
            item->rate = maximum;
            item->loop = initial;
            float *v = item->start;
            int extra = sscanf(line,"clip %*s %*d %*d %*d %f %f %f %f",v,v+1,v+2,v+3);
            if (extra > 0 && (extra != 4 || !isfinite(v[0]+v[1]+v[2]+v[3]))) Failure("clip-origin",clips);
            float *finish = item->finish;
            if (extra == 4 && sscanf(line,"clip %*s %*d %*d %*d %*f %*f %*f %*f %f %f %f %f",finish,finish+1,finish+2,finish+3) == 4 &&
                !isfinite(finish[0]+finish[1]+finish[2]+finish[3])) Failure("clip-end",clips);
            continue;
        }
        float fight, distance;
        if (sscanf(line,"range %47s %f %f",key,&fight,&distance) == 3) {
            MissionRange(key,fight,distance);
            continue;
        }
        if (sscanf(line, "shot %47s %63s", key, model) == 2) {
            MissionShotAlias(key,model);
            continue;
        }
        if (sscanf(line, "projectile %47s %127s", key, model) == 2) {
            MissionProjectile(key,model);
            continue;
        }
        if (sscanf(line, "gun %47s %127s", key, model) == 2) {
            MissionGun(key,model);
            continue;
        }
        int skip = 0;
        if (sscanf(line, "tag %127s %127s %n", model, key, &skip) == 2) {
            vec3_t transform[4] = {{1,0,0},{0,1,0},{0,0,1}};
            char *p = line + skip;
            if (*p) for (int i = 0; i < 12; ++i) {
                char *next;
                float value = strtof(p,&next);
                if (p == next || !isfinite(value)) Failure("tag-transform", i);
                transform[i/3][i%3] = value;
                p = next;
            }
            MissionTag(model, key, transform);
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

/* As with endon, unwind the entire local call chain. An unsupported
   native in a fork never returns invented data to its caller, and the
   independent script which launched it can keep running. */
static void Unsupported(const char *reason)
{
    extern unsigned GetSafeParentLocalId(unsigned);
    int top = scrVmPub.function_count;
    int first = top;
    while (first > 1 && GetSafeParentLocalId(scrVmPub.function_frame_start[first].fs.localId))
        --first;
    if (!live || first <= 1)
        Stop(reason);
    if (!live->blocked++) live->firstBlocked = reason;
    MissionLocation(scrVmPub.function_frame->fs.pos);
    fprintf(stderr,"fork stopped at %u: %s\n",live->world->host->state.tick,reason);
    printf("blocked %u %s\n",live->world->host->state.tick,reason);
    for (int i = first; i <= top; ++i)
        scrVmPub.function_frame_start[i].fs.pos = &g_EndPos;
}
#define SLOT(i) static void Fn##i(void) { Unsupported(native[i]); } \
                static void Method##i(scr_entref_t ref) { Unsupported(native[i]); }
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

SpMission *SpMissionStart(const char *script, SpContact contact)
{
    if (live)
        return NULL;
    int result = setjmp(boundary);
    if (result)
        return result == 1 ? live : NULL;
    setvbuf(stdout, NULL, _IOLBF, 0);
    const char *map = script + (strncmp(script, "maps/", 5) ? 0 : 5);
    MissionInit(map);
    ReadSources(map);
    Scr_Init();
    Scr_InitSystem(1);
    Scr_BeginLoadScripts();
    MissionBind();
    if (!Scr_LoadScript(script))
        Failure("map-script", 0);
    MissionLoadRoles();
    for (unsigned i = 0; i < files; ++i)
        if (!strcmp(sources[i].file,"campaign/fight.gsc"))
            MissionLoadFight();
    scrVarPub.endScriptBuffer = program + currentPos;
    scrCompilePub.script_loading = 0;
    scr_func_t entry = Scr_GetFunctionHandle(script, "main");
    if (!entry)
        Failure("entry", 0);
    puts("compiled");
    live = MissionPrepare();
    /* The opening thread can test a volume before the first world tick. */
    live->contact = contact;
    CallsNotesStart(live);
    CallsSoundStart(live);
    MissionRun(entry);
    return live;
}

int SpMissionTakePrimary(SpId pickup, int fixedAmmo)
{
    if (!live || live->stop) return 0;
    if (setjmp(boundary)) return 0;
    return MissionTakePrimary(pickup,fixedAmmo);
}

int SpMissionTick(SpHost *host)
{
    if (!live || host != live->world->host)
        return 0;
    if (live->stop)
        return live->stop != failed;
    int result = setjmp(boundary);
    if (result) return result == 1;
    return VehicleTick() && MissionTick(host);
}

static int SweepTick(SpHost *host)
{
    return CallsSoundStep(live) && SpWorldTick(live->world, 0, live->contact) && SpMissionTick(host);
}

/* Compare the observable script clock and ordered notifications at
   every boundary, independently of native pointers and struct padding. */
static void Timeline(const SpFrame *f, void *context)
{
    const SpPresentation *ui = context;
    printf("timeline %u %u %u %u %u %u %d %d %d", f->state.tick, f->count,
           f->state.seed, f->state.sequence, scrVarPub.time, live->blocked,
           MissionWaiting(), ui->current, ui->transition);
    for (unsigned i = 0; i < SP_OBJECTIVES; ++i)
        if (*ui->objectives[i].state)
            printf(" o%u=%s", i, ui->objectives[i].state);
    for (unsigned i = 0; i < f->commands; ++i) {
        const SpCommand *e = &f->events[i];
        printf(" %u.%u=%s", e->source.slot, e->source.generation, e->name);
    }
    putchar('\n');
}

int SpMissionSweepMap(const char *script, SpContact contact)
{
    if (!SpMissionStart(script,contact))
        return 2;
    SpHost *host = live->world->host;
    /* An explicit observation window includes ticks with only notify
       listeners. Contacts, sound completions and idle actors still run. */
    unsigned limit = sweepTicks ? sweepTicks : 100;
    while (!live->stop && host->state.tick < limit && (sweepTicks || MissionPending()))
        if (!SpAdvance(host, SP_TICK_MS, SweepTick, timeline ? Timeline : NULL, &live->display))
            return 2;
    MissionStats();
    if (!live->stop)
        puts(MissionWaiting() ? "waiting" : "returned");
    SpMissionFinish();
    return 0;
}

int SpMissionSweep(const char *script)
{
    return SpMissionSweepMap(script,NULL);
}
