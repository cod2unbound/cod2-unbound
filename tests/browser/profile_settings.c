/* The actual startup code and settings registry, with an in-memory profile.
 * The command stand-in accepts the same generated seta lines as the writer. */
#define Com_Printf IgnorePrint
#include "../fidelity/dvar_services.h"
#undef Com_Printf
#include <assert.h>
#include <strings.h>
int CL_AllowDemoCameraSetting(const dvar_t *dvar) { return 0; }
int I_strnicmp(const char *a, const char *b, int n) { return strncasecmp(a, b, n); }
static int com_fullyInitialized, reports, count;
void Com_Printf(const char *format, ...)
{
    if (!strncmp(format, "Left ", 5)) {
        va_list args;
        va_start(args, format);
        count = va_arg(args, int);
        va_end(args);
        ++reports;
    }
}
const char *fs_defaultConfigName = "default_mp.cfg";
static char profile[150000], commands[65536], saved[150000];
static int Com_SafeMode(void) { return 0; }
static void FS_LoadProfileLimits(const char *file) { (void)file; }
int FS_ReadFile(const char *name, void **text)
{
    assert(!strcmp(name, "players/test/config_mp.cfg"));
    *text = strdup(profile);
    return strlen(profile);
}
void FS_FreeFile(void *p) { free(p); }
void Cbuf_AddText(const char *text)
{
    assert(strlen(commands) + strlen(text) < sizeof(commands));
    strcat(commands, text);
}
void Cbuf_Execute(void)
{
    char *line = strtok(commands, "\r\n");
    while (line) {
        char name[64], value[128];
        if (!strcmp(line, "exec players/test/config_mp.cfg")) {
            assert(strlen(profile) < sizeof(commands));
            strcpy(commands, profile);
            line = strtok(commands, "\r\n");
            continue;
        }
        if (sscanf(line, "seta %63s \"%127[^\"]\"", name, value) == 2) {
            Dvar_SetCommand(name, value);
            Dvar_AddFlags(Dvar_FindVar(name), 1);
        }
        line = strtok(NULL, "\r\n");
    }
    commands[0] = 0;
}
void Dvar_WriteDeferred(FILE *file);
void Dvar_ReportDeferred(void);
#include "profile_settings_source.h"
int main(void)
{
    const char *path = "players/test/config_mp.cfg";
    const dvar_t *known = Dvar_RegisterInt("known", 1, 0, 100, 1);
    char *out = profile;
    for (int i = 0; i < 2400; ++i)
        out += sprintf(out, "seta extra_%d \"preserve this value %d\"\r\n", i, i);
    strcpy(out, "seta known \"42\"\nseta late \"23\"\nseta alias \"echo yes; echo no\"\n");
    Com_ExecStartupConfigs(path);
    assert(known->current.integer == 42);
    assert(Dvar_RegisterInt("late", 0, 0, 100, 1)->current.integer == 23);
    assert(!strcmp(Dvar_FindVar("ALIAS")->current.string, "echo yes; echo no"));
#if COD2_CODX
    assert(dvarCount == 2403);
    assert(!strcmp(Dvar_FindVar("extra_2399")->current.string, "preserve this value 2399"));
#else
    assert(dvarCount == 3);
    Dvar_ReportDeferred();
    assert(reports == 1 && count == 2400);
    *out = 0;
    for (int i = 0; i < 2; ++i) {
        FILE *file = fopen("pending.cfg", "w+b");
        assert(file);
        Dvar_WriteDeferred(file);
        rewind(file);
        size_t length = fread(saved, 1, sizeof(saved) - 1, file);
        saved[length] = 0;
        assert(!strcmp(saved, profile));
        fclose(file);
        remove("pending.cfg");
    }
    Dvar_SetCommand("extra_1", "changed");
    assert(!strcmp(Dvar_FindVar("extra_1")->current.string, "changed"));
    com_fullyInitialized = 1;
    strcpy(profile, "seta duplicate \"old\"\nseta DUPLICATE \"new\"\nseta empty \"\"");
    Com_ExecStartupConfigs(path);
    assert(reports == 2 && count == 3);
    assert(!strcmp(Dvar_FindVar("duplicate")->current.string, "new"));
    assert(!strcmp(Dvar_FindVar("empty")->current.string, ""));
    profile[0] = 0;
    Com_ExecStartupConfigs(path);
    assert(!Dvar_FindVar("extra_2"));
#endif
    puts("PASS large shared profile, early and late settings, repeated saves and profile switch");
}
