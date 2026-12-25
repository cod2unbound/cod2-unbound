/* Capture the actual command stream emitted by the host at each snapshot. */
#include "common_types.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

serverStatic_t svs;
const dvar_t *sv_debugReliableCmds;
static client_t guest;
static const char **expected;
static int sequence;

void Com_Printf(const char *fmt, ...) { abort(); }
void Com_Error(int code, const char *fmt, ...) { abort(); }
Bool NET_OutOfBandPrint(netsrc_t sock, netadr_t adr, const char *text) { abort(); }
void SV_DelayDropClient(client_t *client, const char *reason) { abort(); }

void MSG_WriteByte(msg_t *msg, int type) { assert(type == 4); }
void MSG_WriteLong(msg_t *msg, int value) { ++sequence; assert(value == sequence); }
void MSG_WriteString(msg_t *msg, const char *text)
{
    assert(*expected);
    if (strcmp(*expected, text)) {
        fprintf(stderr, "Command %d expected '%s', got '%s'\n", sequence, *expected, text);
        abort();
    }
    ++expected;
}

char *va(const char *fmt, ...) { abort(); }
#include "commands.h"

static void queue(const char *command)
{
    SV_AddServerCommand(&guest, SV_CMD_RELIABLE, command);
}

static void snapshot(const char **commands)
{
    msg_t msg = {0};
    expected = commands;
    sequence = guest.reliableAcknowledge;
    SV_UpdateServerCommandsToClient(&guest, &msg);
    assert(!*expected && guest.reliableSent == sequence);
}

int main(void)
{
    guest.state = 4;
    guest.reliableSequence = guest.reliableSent = guest.reliableAcknowledge = 126;
    queue("t 10");
    queue("t 11");
    snapshot((const char *[]){"t 11", NULL});

    /* A later open cannot replace a command already sent, even before its ack. */
    queue("t 12");
    snapshot((const char *[]){"t 11", "t 12", NULL});
    guest.reliableAcknowledge = guest.reliableSent;
    queue("u");
    snapshot((const char *[]){"u", NULL});

    /* Reverse the pair, preserving other commands in order. */
    queue("t 11");
    queue("v test 1");
    queue("t 10");
    snapshot((const char *[]){"u", "v test 1", "t 10", NULL});
    guest.reliableAcknowledge = guest.reliableSent;
    queue("v test 2");
    queue("v other 1");
    queue("v test 3");
    queue("x 1");
    queue("x 1");
    snapshot((const char *[]){"v other 1", "v test 3", "x 1", "x 1", NULL});
    puts("PASS host menu commands, replacement, resend and acknowledgement");
    return 0;
}
