/* A listen server ends at Disconnect. Its console lives until client exit. */
#include "common_types.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static qboolean initialized;
static dvar_t dedicated;
static const dvar_t *com_dedicated = &dedicated;
static unsigned added, removed;
static const char *names[64];

static void registerCommand(const char *name)
{
    assert(added < sizeof names / sizeof names[0]);
    for (unsigned i = 0; i < added; ++i)
        assert(strcmp(name, names[i]));
    names[added++] = name;
}

#define Cmd_AddCommand(name, function) registerCommand(name)
#define Cmd_SetAutoComplete(...) ((void)0)
#define Cmd_RemoveCommand(name) (++removed)
#include "host_commands_source.h"

int main(void)
{
    SV_AddOperatorCommands();
    const unsigned registered = added;
    const char *required[] = {"map", "devmap", "map_restart", "status", "kick"};
    for (unsigned i = 0; i < sizeof required / sizeof required[0]; ++i) {
        unsigned j = 0;
        while (j < added && strcmp(required[i], names[j]))
            ++j;
        assert(j < added);
    }
    for (int match = 0; match < 2; ++match) {
        SV_RemoveOperatorCommands();
        assert(initialized && removed == 0);
        SV_AddOperatorCommands();
        assert(added == registered);
    }
    printf("PASS %u host commands retained across two shutdowns\n", added);
}
