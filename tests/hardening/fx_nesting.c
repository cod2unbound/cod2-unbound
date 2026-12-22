/* Effect files whose groups are nested without end, and effect files that
 * name each other in a circle: FX_RegisterEffect (FxScheduler_load_obj.c and
 * GenericParser2.c, whole files) with the production FX_TryRegisterEffect.
 * Both ran the stack out, and a name of 64 characters or more was written past
 * its buffer. Each case runs in its own process. */
#include "common_types.h"
#include "imports.h"
#include <setjmp.h>
#include <signal.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/wait.h>
#include <unistd.h>

extern EffectTemplate *FX_RegisterEffect(const char *fileName);
extern EffectTemplate *FX_ParseEffect(GenericParser2 *parser, const char *name);
extern void FX_CreateDefaultEffect(void);
extern EffectTemplate *defaultEffect;

static byte developer;
byte *fx_developer_check_ptr = &developer;
static char *text;
static int failing, opened, tooDeep, namesItself, nestedGroups, tooLong;

void FX_Print(const char *fmt, ...)
{
    char line[1024];
    va_list args;
    va_start(args, fmt);
    vsnprintf(line, sizeof(line), fmt, args);
    va_end(args);
    nestedGroups += strstr(line, "groups are nested too deeply") != NULL;
    tooDeep += strstr(line, "name each other too deeply") != NULL;
    tooLong += strstr(line, "name is too long") != NULL;
    namesItself += strstr(line, "names itself") != NULL;
}
static jmp_buf stopped;
static int stops;
void Com_Error(int code, const char *fmt, ...)
{
    (void)code;
    if (!strcmp(fmt, "out of memory")) {
        ++stops;
        longjmp(stopped, 1);
    }
    fprintf(stderr, "error: %s\n", fmt);
    exit(3);
}

void *Z_MallocInternal(int size) { return calloc(1, (size_t)size); }
void Z_FreeInternal(void *p) { free(p); }
void *Hunk_AllocateTempMemoryInternal(int size) { return malloc((size_t)size); }
void Hunk_FreeTempMemory(void *p) { free(p); }
void *Hunk_AllocAlignInternal(int size, int align) { (void)align; return calloc(1, (size_t)size); }
int Com_sprintf(char *out, int size, const char *fmt, ...)
{
    va_list args;
    va_start(args, fmt);
    int length = vsnprintf(out, (size_t)size, fmt, args);
    va_end(args);
    return length;
}
void I_strncpyz(char *out, const char *in, int size) { snprintf(out, (size_t)size, "%s", in); }
int strcmpi(const char *a, const char *b) { return strcasecmp(a, b); }
int stricmp(const char *a, const char *b) { return strcasecmp(a, b); }
int strnicmp(const char *a, const char *b, size_t n) { return strncasecmp(a, b, n); }
char *strlwr(char *s) { return s; }
void Com_StripExtension(const char *in, char *out)
{
    strcpy(out, in);
    if (strrchr(out, '.'))
        *strrchr(out, '.') = '\0';
}

/* The effects: "groups<n>" is one effect with groups n deep, "chain<n>"
 * names chain<n-1> and so on down to chain0, "self" names itself twice,
 * "one" and "two" name each other twice. */
static int build(const char *name)
{
    char *end;
    int n;

    text = calloc(1, 1 << 20);
    end = text;
    if (sscanf(name, "fx/groups%d", &n) == 1) {
        for (int i = 0; i < n; ++i)
            end += sprintf(end, "%s\n{\n", i ? "a" : "particle");
        for (int i = 0; i < n; ++i)
            end += sprintf(end, "}\n");
    } else if (sscanf(name, "fx/chain%d", &n) == 1) {
        end += n ? sprintf(end, "particle\n{\n playfx fx/chain%d\n}\n", n - 1) : sprintf(end, "particle\n{\n}\n");
    } else if (!strcmp(name, "fx/self.efx") || !strcmp(name, "fx/one.efx") || !strcmp(name, "fx/two.efx")) {
        const char *other = strstr(name, "self") ? "self" : strstr(name, "one") ? "two" : "one";
        for (int i = 0; i < 2; ++i)
            end += sprintf(end, "particle\n{\n playfx fx/%s.efx\n}\n", other);
    } else {
        end += sprintf(end, "particle\n{\n}\n");
    }
    ++opened;
    return (int)(end - text);
}
int FS_FOpenFileByMode(const char *name, fileHandle_t *file, fsMode_t mode) { (void)mode; *file = 1; return build(name); }
int FS_FOpenFileRead(const char *name, fileHandle_t *file, qboolean unique) { (void)unique; *file = 1; return build(name); }
int FS_Read(void *out, int length, int file) { (void)file; memcpy(out, text, (size_t)length); free(text); return length; }
void FS_FCloseFile(fileHandle_t file) { (void)file; }

void PrimitiveTemplate_Init(const PrimitiveTemplate *p) { (void)p; }
void PrimitiveTemplate_Shutdown(const PrimitiveTemplate *p) { (void)p; }
Bool PrimitiveTemplate_ParsePrimitive(const PrimitiveTemplate *p, GPGroup *group)
{
    (void)p;
    if (failing)
        Com_Error(1, "out of memory");
    for (GPValue *pair = group->pairList; pair; pair = (GPValue *)((GPObject *)pair)->next)
        if (!strcmp(pair->name, "playfx") && !FX_RegisterEffect(((GPObject *)pair->valueList)->name))
            return 0;
    return 1;
}
extern void GenericParser2_GenericParser2(const GenericParser2 *parser);
extern void ZN14GenericParser2D1Ev(GenericParser2 *parser);
#include "fx_nesting_source.h"

static int run(int test)
{
    EffectTemplate *fx;

    FX_InitTemplates();
    FX_CreateDefaultEffect();
    opened = 0;
    switch (test) {
    case 0:
        fx = FX_RegisterEffect("fx/groups32.efx");
        return fx && fx != defaultEffect && !nestedGroups;
    case 1:
        return FX_RegisterEffect("fx/groups33.efx") == defaultEffect && nestedGroups == 1 &&
               FX_RegisterEffect("fx/groups3.efx") != defaultEffect && nestedGroups == 1;
    case 2:
        return FX_RegisterEffect("fx/groups100000.efx") == defaultEffect && nestedGroups == 1;
    case 3:
        fx = FX_RegisterEffect("fx/self.efx");
        return fx && fx != defaultEffect && fx->mPrimitiveCount == 2 && opened == 1 && namesItself == 2;
    case 4:
        fx = FX_RegisterEffect("fx/one.efx");
        return fx && fx != defaultEffect && opened == 2 && namesItself == 2;
    case 5:
        fx = FX_RegisterEffect("fx/chain31.efx");
        return fx && fx != defaultEffect && opened == 32 && !tooDeep;
    case 6:
        fx = FX_RegisterEffect("fx/chain200.efx");
        return fx && fx != defaultEffect && opened == 32 && tooDeep == 1;
    case 7:
        /* Each error leaves an effect half loaded, as Com_ErrorCleanup finds it. */
        failing = 1;
        for (volatile int i = 0; i < 40; ++i) {
            if (!setjmp(stopped))
                FX_RegisterEffect("fx/plain.efx");
            FX_ErrorCleanup();
        }
        failing = 0;
        fx = FX_RegisterEffect("fx/plain.efx");
        return stops == 40 && fx && fx != defaultEffect && !namesItself && !tooDeep;
    case 8: {
        /* "fx/", 56 characters and ".efx" are the most that can be opened. */
        static const char start[] = "fx/plain";
        char longest[256];

        memset(longest, 'a', sizeof(longest));
        memcpy(longest, start, sizeof(start) - 1);
        strcpy(longest + 3 + 56, ".efx");
        fx = FX_RegisterEffect(longest);
        if (!fx || fx == defaultEffect || tooLong || opened != 1)
            return 0;
        for (int length = 64; length < 250; length += 185) {
            memset(longest, 'a', sizeof(longest));
            memcpy(longest, start, sizeof(start) - 1);
            longest[3 + length] = 0;
            if (FX_RegisterEffect(longest) != defaultEffect)
                return 0;
        }
        return tooLong == 2 && opened == 1;
    }
    default:
        fx = FX_RegisterEffect("fx/plain.efx");
        return fx && fx != defaultEffect && fx == FX_RegisterEffect("fx/plain.efx") && opened == 1;
    }
}

int main(void)
{
    static const char *const names[] = {
        "groups at the limit", "groups past the limit", "very deep groups", "an effect that names itself",
        "two effects that name each other", "a chain at the limit", "a chain past the limit",
        "loading again after an error", "a name that is too long", "an ordinary effect"};
    int failures = 0;
    for (int i = 0; i < 10; ++i) {
        int status;
        pid_t child = fork();
        if (!child) {
            alarm(20);
            _exit(!run(i));
        }
        waitpid(child, &status, 0);
        if (status) {
            fprintf(stderr, "failed: %s\n", names[i]);
            ++failures;
        }
    }
    return failures != 0;
}
