/* Seven of the CoD2x script commands a mod may use on a match hosted in a page. An unknown command
 * would stop the mod's map from loading.
 * Run with emcc -O2 -UNDEBUG -DWEB_BUILD=1 -DCOD2_CODX=1 -DCOD2_FEATURE_SCRIPT_NET=1 -w -Isrc
 * -Isrc/headers -Isrc/PC/qcommon -Isrc/web/seams -I. tests/browser/cod2x_host_script.c
 * -sERROR_ON_UNDEFINED_SYMBOLS=0 -o script.js && node script.js */
#include "PC/game_mp/g_client_script_cmd_mp.c"
#include <assert.h>
#include <stdarg.h>
#include <stdio.h>

static gentity_t entities[2];
void *imp_g_entities = entities;
static gclient_t client;
/* What the rest of the file reads. */
level_locals_t level;
scr_const_t scr_const;
entityHandler_t entityHandlers[20];
static dvar_t zero;
const dvar_t *player_dmgtimer_timePerPoint = &zero, *player_dmgtimer_maxTime = &zero, *g_knockback = &zero,
             *g_clonePlayerMaxVelocity = &zero, *g_voiceChatTalkingDuration = &zero;
scr_data_t g_scr_data;
bgs_t level_bgs;
static playerState_t player;
static char result[128];
static vec3_t vector;
static int flag, errors, undefined;

const char *SV_Cod2xClientHwid(int n) { return n == 1 ? "c0d2eb1a8e673add27345704a1fc6033" : ""; }
const char *SV_Cod2xClientDigest(int n) { return "digest"; }
const char *SV_Cod2xClientAuthorization(int n) { return "KEY_IS_GOOD"; }
void SV_Cod2xClientIp(int n, unsigned char ip[4]) { ip[0] = 8; ip[1] = 7; ip[2] = 6; ip[3] = 255; }
playerState_t *SV_GameClientNum(int n) { assert(n == 1); return &player; }
void G_GetPlayerViewOrigin(const gentity_t *entity, vec_t *origin)
{
    assert(entity == &entities[1]);
    origin[0] = 1;
    origin[1] = 2;
    origin[2] = 60;
}
int I_stricmp(const char *a, const char *b) { return strcasecmp(a, b); }
int Com_sprintf(char *out, int size, const char *format, ...)
{
    va_list args;
    va_start(args, format);
    int used = vsnprintf(out, size, format, args);
    va_end(args);
    return used;
}
const char *va(const char *format, ...) { return format; }
void Scr_AddString(const char *text) { snprintf(result, sizeof(result), "%s", text); }
void Scr_AddVector(const vec_t *value) { memcpy(vector, value, sizeof(vector)); }
void Scr_AddBool(int value) { flag = value; }
void Scr_AddUndefined(void) { ++undefined; }
void Scr_Error(const char *text) { ++errors; }

static void call(const char *name, int number)
{
    int type = -1;
    BuiltinMethod method = Player_Cod2xGetMethod(&name, &type);
    scr_entref_t entity = {0};
    assert(method && type == 0);
    entity.entnum = number;
    result[0] = 0;
    ((void (*)(scr_entref_t))method)(entity); /* as scr_vm.c calls it */
}

int main(void)
{
    entities[1].client = &client;
    call("getHWID", 1);
    assert(!strcmp(result, "c0d2eb1a8e673add27345704a1fc6033"));
    call("gethwid", 1);
    assert(result[0]);
    call("getIp", 1);
    assert(!strcmp(result, "8.7.6.255"));
    call("getCDKeyHash", 1);
    assert(!strcmp(result, "digest"));
    call("getAuthorizationStatus", 1);
    assert(!strcmp(result, "KEY_IS_GOOD"));
    call("getStance", 1);
    assert(!strcmp(result, "stand"));
    player.pm_flags = 1;
    call("getStance", 1);
    assert(!strcmp(result, "prone"));
    player.pm_flags = 2;
    call("getStance", 1);
    assert(!strcmp(result, "crouch"));
    call("getViewOrigin", 1);
    assert(vector[0] == 1 && vector[2] == 60);
    call("isUsingTurret", 1);
    assert(!flag);
    entities[1].s.eFlags = 0x200;
    call("isUsingTurret", 1);
    assert(flag);

    /* Something that is no player leaves undefined and an error, and an empty slot has no view. */
    assert(!errors && !undefined);
    call("getHWID", 64);
    call("getViewOrigin", 0);
    assert(errors == 2 && undefined == 2 && !result[0]);

    printf("CoD2x script commands on a browser host: pass\n");
    return 0;
}
