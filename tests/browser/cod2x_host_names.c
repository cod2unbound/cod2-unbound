/* Names lose their colour codes in script messages and with stripColorCodes on a match hosted in a page.
 * Run with emcc -O2 -UNDEBUG -DWEB_BUILD=1 -DCOD2_CODX=1 -DCOD2_FEATURE_SCRIPT_NET=1 -w -Isrc
 * -Isrc/headers -Isrc/PC/qcommon -Isrc/web/seams -I. tests/browser/cod2x_host_names.c
 * -sERROR_ON_UNDEFINED_SYMBOLS=0 -o names.js && node names.js */
#include "PC/game_mp/g_scr_main_mp.c"
#include "PC/server_mp/cod2x_server.c"
#include <assert.h>
#include <stdarg.h>
#include <stdio.h>

static char result[1024];
static gentity_t entity;
static gclient_t client;

int I_stricmp(const char *a, const char *b) { return strcasecmp(a, b); }
const char *Scr_GetString(unsigned int n) { return "^1Al^^22ice$5"; }
void Scr_AddString(const char *text) { snprintf(result, sizeof(result), "%s", text); }
unsigned int Scr_GetNumParam(void) { return 1; }
int Scr_GetType(unsigned int n) { return 1; }
int Scr_GetPointerType(unsigned int n) { return 0x15; }
gentity_t *Scr_GetEntity(unsigned int n) { return &entity; }
const char *va(const char *format, ...)
{
    static char text[1024];
    va_list args;
    va_start(args, format);
    vsnprintf(text, sizeof(text), format, args);
    va_end(args);
    return text;
}

int main(void)
{
    const char *name = "stripcolorcodes";
    int type = -1;
    BuiltinFunction strip = Scr_GetFunction(&name, &type);
    assert(strip && type == 0 && !strcmp(name, "stripColorCodes"));
    ((void (*)(void))strip)(); /* as scr_vm.c calls it */
    assert(!strcmp(result, "Alice"));

    entity.client = &client;
    strcpy(client.sess.cs.name, "^1Al^^22ice");
    Scr_ConstructMessageString(0, 0, "test", result, sizeof(result));
    assert(!strcmp(result, "\x15" "Alice^7"));

    printf("CoD2x names on a browser host: pass\n");
    return 0;
}
