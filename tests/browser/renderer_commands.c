/* Exercise R_RegisterCmds with the empty legacy callback slots of a wasm build. */
#include "common_types.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

extern void R_RegisterCmds(void);
extern void R_UnregisterCmds(void);

refimport_t ri;
xcommand_t R_ReloadMaterialTextures_f, R_LoadSun_f, R_SaveSun_f, R_SmcStats_f, R_SmcFlush_f;

static const char *called;
void R_Cmd_ReloadMaterialTextures(void) { called = "reloadmaterialtextures"; }
void R_Cmd_LoadSun(void) { called = "r_loadsun"; }
void R_Cmd_SaveSun(void) { called = "r_savesun"; }
void R_StaticModelCacheStats_f(void) { called = "r_smc_stats"; }
void R_StaticModelCacheFlush_f(void) { called = "r_smc_flush"; }
void R_ImageList_f(void) { called = "imagelist"; }
void Material_UpdatePicmipAll(void) { called = "r_applyPicmip"; }
void R_ScreenshotCommand(GfxScreenshotType type)
{
    called = type == R_SCREENSHOT_TGA ? "screenshot" : "screenshotJpeg";
}

static const char *names[] = {
    "reloadmaterialtextures", "r_loadsun", "r_savesun", "r_smc_stats", "r_smc_flush",
    "imagelist", "r_applyPicmip", "screenshot", "screenshotJpeg"
};
enum { COMMAND_COUNT = sizeof(names) / sizeof(*names) };
static xcommand_t commands[COMMAND_COUNT];

static void add_command(const char *name, xcommand_t command)
{
    for (unsigned i = 0; i < COMMAND_COUNT; ++i) {
        if (!strcmp(name, names[i])) {
            assert(!commands[i]);
            commands[i] = command;
            return;
        }
    }
}

static void remove_command(const char *name)
{
    for (unsigned i = 0; i < COMMAND_COUNT; ++i)
        if (!strcmp(name, names[i]))
            commands[i] = NULL;
}

int main(void)
{
    int failures = 0;
    ri.Cmd_AddCommand = add_command;
    ri.Cmd_RemoveCommand = remove_command;
    R_RegisterCmds();
    for (unsigned i = 0; i < COMMAND_COUNT; ++i) {
        called = NULL;
        if (commands[i])
            commands[i]();
        if (!called || strcmp(called, names[i])) {
            fprintf(stderr, "Wrong or missing callback for %s\n", names[i]);
            ++failures;
        }
    }
    R_UnregisterCmds();
    for (unsigned i = 0; i < COMMAND_COUNT; ++i)
        assert(!commands[i]);
    return failures != 0;
}
