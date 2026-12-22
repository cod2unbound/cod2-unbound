/* CL_ServerIdWhileConnected (src/PC/client_mp/cl_parse_mp.c): a server that
 * restarts the round while a client downloads sends its new id in a command that
 * sets configstring 1. The client has no game module then, so nothing ran that
 * command and every message kept the old id, which the server ignores. The id is
 * now read from the command, whole or in parts, and only in that state. */
#include "common_types.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static clientConnection_t connection;
static clientActive_t active;
static clientConnection_t *connectionPointer = &connection;
static clientConnection_t **clc_ptr = &connectionPointer;
static clientActive_t *cl = &active;
static int failures;

#define CHECK(expr)                                                        \
    do {                                                                   \
        if (!(expr)) {                                                     \
            fprintf(stderr, "%s:%d: failed: %s\n", __FILE__, __LINE__, #expr); \
            ++failures;                                                    \
        }                                                                  \
    } while (0)

void Com_Printf(const char *fmt, ...) { (void)fmt; }
void Com_Error(int code, const char *fmt, ...) { (void)code; fprintf(stderr, "Com_Error: %s\n", fmt); exit(1); }
char *Info_ValueForKey(const char *s, const char *key);

#include "server_id_source.h"

static int after(int state, int id, const char *command)
{
    connection.state = (connstate_t)state;
    active.serverId = id;
    CL_ServerIdWhileConnected(command);
    return active.serverId;
}

int main(void)
{
    static char part[1024], parts[0x2100];
    int i;

    /* fast_restart: only the low half of the id changes. */
    CHECK(after(CA_CONNECTED, 16, "d 1 \\sv_pure\\1\\sv_serverid\\17\\sv_cheats\\0") == 17);
    /* With a game module running, or before the server answered, nothing changes here. */
    CHECK(after(CA_LOADING, 16, "d 1 \\sv_serverid\\17") == 16);
    CHECK(after(CA_ACTIVE, 16, "d 1 \\sv_serverid\\17") == 16);
    CHECK(after(CA_CHALLENGING, 16, "d 1 \\sv_serverid\\17") == 16);
    connection.demoplaying = 1;
    CHECK(after(CA_CONNECTED, 16, "d 1 \\sv_serverid\\17") == 16);
    connection.demoplaying = 0;

    /* Other commands and other configstrings. */
    CHECK(after(CA_CONNECTED, 16, "") == 16);
    CHECK(after(CA_CONNECTED, 16, "d") == 16);
    CHECK(after(CA_CONNECTED, 16, "d 1 ") == 16);
    CHECK(after(CA_CONNECTED, 16, "n") == 16);
    CHECK(after(CA_CONNECTED, 16, "d 11 \\sv_serverid\\17") == 16);
    CHECK(after(CA_CONNECTED, 16, "h \"\\sv_serverid\\17\"") == 16);
    CHECK(after(CA_CONNECTED, 16, "d 1 \\sv_pure\\1") == 16);

    /* A long system info in three parts, the id cut in two. */
    CHECK(after(CA_CONNECTED, 16, "x 1 \\sv_pure\\1\\sv_ser") == 16);
    CHECK(after(CA_CONNECTED, 16, "x 0 \\sv_serverid\\99") == 16);
    CHECK(after(CA_CONNECTED, 16, "y 1 verid\\1") == 16);
    CHECK(after(CA_CONNECTED, 16, "z 1 8\\sv_cheats\\0") == 18);
    /* A last part whose first part never came. */
    CHECK(after(CA_CONNECTED, 16, "x 1 ") == 16);
    CHECK(after(CA_CONNECTED, 16, "z 1 \\sv_serverid\\19") == 16);

    /* Parts past the size of an info string are dropped, not written. */
    memset(part, 'a', sizeof(part) - 1);
    memcpy(part, "x 1 ", 4);
    after(CA_CONNECTED, 16, part);
    for (i = 0; i < 20; ++i) {
        part[0] = 'y';
        after(CA_CONNECTED, 16, part);
    }
    CHECK(after(CA_CONNECTED, 16, "z 1 \\sv_serverid\\20") == 16);
    memset(parts, 'b', sizeof(parts) - 1);
    memcpy(parts, "x 1 ", 4);
    CHECK(after(CA_CONNECTED, 16, parts) == 16);

    if (failures)
        fprintf(stderr, "server_id: %d failed\n", failures);
    else
        puts("server_id: all checks passed");
    return failures != 0;
}
