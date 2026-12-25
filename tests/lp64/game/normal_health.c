/* Exercise the multiplayer script builtins with client and map entities. */
#include "common_types.h"
#include <assert.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

extern void ScrCmd_SetNormalHealth(scr_entref_t ref);
extern void ScrCmd_GetNormalHealth(scr_entref_t ref);
gentity_t g_entities[1024];
static gclient_t client;
static float input, output;
static int errors, commands;
static const scr_entref_t ref = {.entnum = 3};

float Scr_GetFloat(unsigned index) { assert(index == 0); return input; }
void Scr_AddFloat(float value) { output = value; }
void Scr_ObjectError(const char *msg) { assert(0); }
void Com_Printf(const char *fmt, ...)
{
    assert(strcmp(fmt, "ERROR: Cannot setnormalhealth to 0 or below.\n") == 0);
    ++errors;
}
const char *va(const char *fmt, ...)
{
    assert(strcmp(fmt, "%c \"%i\"") == 0);
    static char command[32];
    va_list args;
    va_start(args, fmt);
    vsnprintf(command, sizeof(command), fmt, args);
    va_end(args);
    return command;
}
void SV_GameSendServerCommand(int number, svscmd_type type, const char *text)
{
    assert(number == ref.entnum && type == SV_CMD_CAN_IGNORE);
    assert(strcmp(text, "I \"0\"") == 0);
    ++commands;
}

static void Check(float fraction, int expected, int rejected)
{
    gentity_t *entity = &g_entities[ref.entnum];
    entity->health = 77;
    input = fraction;
    commands = errors = 0;
    ScrCmd_SetNormalHealth(ref);
    printf("fraction %.8g stored %d errors %d\n", input, entity->health, errors);
    assert(entity->health == expected && errors == rejected);
    assert(commands == (entity->client != NULL));
    ScrCmd_GetNormalHealth(ref);
    assert(output == (entity->client ? (float)expected / client.sess.maxHealth : (float)expected));
}

int main(void)
{
    gentity_t *entity = &g_entities[ref.entnum];
    entity->client = &client;
    client.sess.maxHealth = 100;
    Check(0.125f, 12, 0);
    Check(0.375f, 38, 0);
    Check(0.124f, 12, 0);
    Check(0.126f, 13, 0);
    Check(1.25f, 100, 0);
    Check(0, 77, 1);
    client.sess.maxHealth = 1;
    Check(0.5f, 77, 1);
    entity->client = NULL;
    entity->maxHealth = 100;
    Check(0.375f, 37, 0);
    entity->maxHealth = 0;
    Check(1, 1, 0);
}
