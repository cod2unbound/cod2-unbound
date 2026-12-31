/* A resolution the display does not offer (r_mode; Dvar_SetFromStringFromSource,
 * src/PC/universal/dvar.c, and the Windows adapter list in
 * src/PC/gfx_d3d/r_init.c).
 *
 * A display can change between two starts, so a saved size and a launch command
 * step down to the nearest size that fits. After startup the same value, typed or
 * from a file, is refused with the list of offered sizes and changes nothing. */
#include "common_types.h"
#include <ctype.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include "platform/macos_display_modes.h"

static int failures;
#define CHECK(expr)                                                        \
    do {                                                                   \
        if (!(expr)) {                                                     \
            fprintf(stderr, "%s:%d: failed: %s\n", __FILE__, __LINE__, #expr); \
            ++failures;                                                    \
        }                                                                  \
    } while (0)

int dvarCount, dvar_modifiedFlags;
dvar_t *sortedDvars;
const char str_00219524[] = "off", str_00219528[] = "on";
static char console[8192];

const dvar_t *Dvar_FindVar(const char *name);
const char *Dvar_GetVariantString(const char *name);
const dvar_t *Dvar_RegisterEnum(const char *name, const char **values, int defaultIndex, unsigned short flags);
const char *Dvar_EnumToString(const dvar_t *dvar);
void Dvar_ChangeResetValue(const dvar_t *dvar, DvarValue value);
void Dvar_UpdateEnumDomain(const dvar_t *dvar, const char **values);
void Dvar_SetInt(const dvar_t *dvar, int value);
void Dvar_SetFromStringByName(const char *name, const char *value);
void Dvar_SetCommand(const char *name, const char *value);
void Dvar_UnregisterSystem(int flag);

static void Append(const char *format, va_list args)
{
    size_t used = strlen(console);
    vsnprintf(console + used, sizeof(console) - used, format, args);
}
void Com_Printf(const char *format, ...)
{
    va_list args;
    va_start(args, format);
    Append(format, args);
    va_end(args);
}
static void Print(int level, const char *format, ...)
{
    va_list args;
    (void)level;
    va_start(args, format);
    Append(format, args);
    va_end(args);
}
void Com_Error(int code, const char *format, ...) { (void)code; fprintf(stderr, "Com_Error: %s\n", format); exit(1); }
void Com_PrintMessage(int channel, const char *message) { (void)channel; (void)message; }
char *CopyStringInternal(const char *s) { return strdup(s); }
void Z_FreeInternal(void *p) { free(p); }
void *Z_MallocInternal(int n) { return malloc((size_t)n); }
int I_stricmp(const char *a, const char *b) { return strcasecmp(a, b); }
int stricmp(const char *a, const char *b) { return strcasecmp(a, b); }
int strnicmp(const char *a, const char *b, size_t n) { return strncasecmp(a, b, n); }
int ___tolower(int c) { return tolower(c); }
void I_strncpyz(char *out, const char *s, int n) { snprintf(out, (size_t)n, "%s", s); }
char *va(const char *format, ...)
{
    static char out[4096];
    va_list args;
    va_start(args, format);
    vsnprintf(out, sizeof(out), format, args);
    va_end(args);
    return out;
}

static struct {
    const char *(*Dvar_GetVariantString)(const char *);
    const dvar_t *(*Dvar_RegisterEnum)(const char *, const char **, int, unsigned short);
    void (*Dvar_ChangeResetValue)(const dvar_t *, DvarValue);
    void (*Dvar_UpdateEnumDomain)(const dvar_t *, const char **);
    void (*Dvar_SetInt)(const dvar_t *, int);
    const char *(*Dvar_EnumToString)(const dvar_t *);
    void (*Printf)(int, const char *, ...);
} ri = { Dvar_GetVariantString, Dvar_RegisterEnum, Dvar_ChangeResetValue, Dvar_UpdateEnumDomain,
         Dvar_SetInt, Dvar_EnumToString, Print };

static DxGlobals dx;
const dvar_t *r_mode, *r_displayRefresh;
static const D3DDISPLAYMODE offered[] = {
    {1920, 1080, 60, 22}, {1280, 720, 75, 22}, {1920, 1080, 50, 22}, {1920, 1080, 60, 22}
};
static UINT Count(void *d, UINT a, int f) { return sizeof(offered) / sizeof(*offered); }
static HRESULT Mode(void *d, UINT a, int f, UINT i, D3DDISPLAYMODE *out) { *out = offered[i]; return 0; }
static UINT R_MacDisplayModeCount(void) { return Count(NULL, 0, 22); }
static HRESULT R_MacDisplayMode(UINT i, D3DDISPLAYMODE *out) { return Mode(NULL, 0, 22, i, out); }
static void R_FatalInitError(const char *text) { fprintf(stderr, "%s\n", text); abort(); }
#include "display_mode_source.h"

static const char *sizes[] = { "1024x768", "1280x720", "1440x900", "1920x1080", NULL };
static const char *smaller[] = { "1024x768", "1280x720", NULL };
static const char *rates[] = { "60 Hz", "75 Hz", NULL };

static const char *Name(const dvar_t *dvar, int index) { return dvar->domain.enumeration.strings[index]; }
static const dvar_t *Register(const char *name, const char **names)
{
    char requested[24] = "";
    const dvar_t *previous = R_SaveAdapterEnum(name, requested, sizeof(requested));
    return R_RegisterAdapterEnum(name, previous, names, 0, requested);
}

int main(void)
{
    const dvar_t *mode, *rate;

    /* A saved size: its line runs before the renderer knows the display. */
    Dvar_SetCommand("r_mode", "1600x900");
    Dvar_SetCommand("r_displayRefresh", "144 Hz");
    mode = Register("r_mode", sizes);
    rate = Register("r_displayRefresh", rates);
    CHECK(!strcmp(Name(mode, mode->current.integer), "1440x900"));
    CHECK(strstr(console, "no longer offers r_mode 1600x900; using 1440x900"));
    CHECK(rate->current.integer == 0 && !strstr(console, "144 Hz"));

    /* A launch command runs again after the renderer has started. */
    console[0] = 0;
    Dvar_SetCommand("r_mode", "1900x1000");
    CHECK(!strcmp(Name(mode, mode->latched.integer), "1440x900"));
    CHECK(strstr(console, "no longer offers r_mode 1900x1000; using 1440x900"));
    CHECK(!strstr(console, "valid value"));

    Dvar_FinishStartup();

    /* Typed, or from a file run later: use the original enum reset. */
    console[0] = 0;
    Dvar_SetCommand("r_mode", "1600x901");
    CHECK(mode->latched.integer == mode->reset.integer);
    CHECK(strstr(console, "'1600x901' is not a valid value for dvar 'r_mode'\n"));
    CHECK(!strstr(console, "1920x1080"));
    CHECK(!strstr(console, "no longer offers"));
    Dvar_SetCommand("r_mode", "silly");
    CHECK(mode->latched.integer == mode->reset.integer);

    /* An offered size still waits for the restart, and a refusal resets it. */
    console[0] = 0;
    Dvar_SetCommand("r_mode", "1920x1080");
    CHECK(!strcmp(Name(mode, mode->latched.integer), "1920x1080"));
    CHECK(strstr(console, "will be changed upon restarting") && !strstr(console, "valid value"));
    Dvar_SetCommand("r_mode", "1600x900");
    CHECK(mode->latched.integer == mode->reset.integer);

    /* Set a valid size before simulating a change of display. */
    Dvar_SetCommand("r_mode", "1920x1080");

    /* Other settings with a list keep the original's rule: the reset value. */
    Dvar_SetCommand("r_displayRefresh", "75 Hz");
    CHECK(rate->latched.integer == 1);
    Dvar_SetCommand("r_displayRefresh", "144 Hz");
    CHECK(rate->latched.integer == 0);

    /* The display changed before a renderer restart. */
    Dvar_UnregisterSystem(0x2000);
    mode = Register("r_mode", smaller);
    CHECK(!strcmp(Name(mode, mode->current.integer), "1280x720"));
    /* A fallback to another adapter finds the setting still registered. */
    mode = Register("r_mode", sizes);
    CHECK(!strcmp(Name(mode, mode->current.integer), "1280x720"));
    Dvar_SetInt(mode, 3);
    mode = Register("r_mode", smaller);
    CHECK(!strcmp(Name(mode, mode->current.integer), "1280x720"));

    /* A saved rate and a menu selection both cross renderer registration.
     * 75 Hz exists only at the smaller size. Show the rate actually used. */
    void *methods[] = { NULL, NULL, NULL, NULL, NULL, NULL, Count, Mode };
    void **table = methods;
    dx.d3d9 = (IDirect3D9 *)&table;
    Dvar_UnregisterSystem(0x2000);
    Dvar_SetFromStringByName("r_displayRefresh", "50 Hz");
    CHECK(!strcmp(Dvar_GetVariantString("r_displayRefresh"), "50 Hz"));
    EarlyRefresh();
    CHECK(R_InitNativeDisplayModes());
    CHECK(r_displayRefresh->domain.enumeration.stringCount == 3);
    CHECK(DeviceRefresh(1920, 1080, 1) == 50);
    CHECK(!strcmp(Dvar_GetVariantString("r_displayRefresh"), "50 Hz"));
    Dvar_SetCommand("r_displayRefresh", "75 Hz");
    Dvar_UnregisterSystem(0x2000);
    EarlyRefresh();
    CHECK(R_InitNativeDisplayModes());
    CHECK(DeviceRefresh(1280, 720, 1) == 75);
    CHECK(DeviceRefresh(1920, 1080, 0) == 60);
    CHECK(!strcmp(Dvar_GetVariantString("r_displayRefresh"), "75 Hz"));
    CHECK(DeviceRefresh(1920, 1080, 1) == 60);
    CHECK(!strcmp(Dvar_GetVariantString("r_displayRefresh"), "60 Hz"));

    if (failures)
        fprintf(stderr, "display_mode: %d failure(s)\n", failures);
    else
        puts("display_mode: an unlisted resolution steps down at the start and is refused afterwards");
    return failures != 0;
}
