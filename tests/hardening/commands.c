/* ClientCommand (src/PC/game_mp/g_cmds_mp.c), compiled from the whole
 * production file: a player's "printentities" prints the entity list only
 * with cheats on, like "entitycount" beside it. Before the fix any player could
 * print up to 1,024 lines to the server console and log, as often as they
 * liked. Engine services the file calls are small stand-ins; any other one
 * aborts. */
#include "common_types.h"
#include <stdio.h>
#include <stdlib.h>

extern void ClientCommand(int clientNum);

static int failures;

#define CHECK(expr)                                                        \
    do {                                                                   \
        if (!(expr)) {                                                     \
            fprintf(stderr, "%s:%d: failed: %s\n", __FILE__, __LINE__, #expr); \
            ++failures;                                                    \
        }                                                                  \
    } while (0)

level_locals_t level;
gentity_t g_entities[64];
static gclient_t clients[1];
static dvar_t cheatsDvar;
const dvar_t *g_cheats = &cheatsDvar;
static const char *command;
static int printed;

void Com_Printf(const char *fmt, ...) { (void)fmt; }
void SV_Cmd_ArgvBuffer(int arg, char *buffer, int bufferLength)
{
    snprintf(buffer, (size_t)bufferLength, "%s", arg == 0 ? command : "");
}
int SV_Cmd_Argc(void) { return 1; }
int I_stricmp(const char *a, const char *b)
{
    for (;; ++a, ++b) {
        int x = *a >= 'A' && *a <= 'Z' ? *a + 32 : *a;
        int y = *b >= 'A' && *b <= 'Z' ? *b + 32 : *b;
        if (x != y)
            return x - y;
        if (!x)
            return 0;
    }
}
void G_PrintEntities(void) { ++printed; }

static void run(const char *text)
{
    command = text;
    ClientCommand(0);
}

int main(void)
{
    g_entities[0].client = clients;

    cheatsDvar.current.enabled = 0;
    run("printentities");
    run("PrintEntities");
    CHECK(printed == 0);

    cheatsDvar.current.enabled = 1;
    run("printentities");
    CHECK(printed == 1);

    if (failures) {
        fprintf(stderr, "%d checks failed\n", failures);
        return 1;
    }
    return 0;
}
