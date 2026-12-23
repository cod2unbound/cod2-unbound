/* A server, or the files of its mod, chooses these numbers and lengths. The browser build has 32-bit pointers, so it
 * takes none of the 64-bit branches: the limits have to hold in the branches it does take. */
#include <assert.h>
#include <setjmp.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define COD2_RECONCILED 1
#define COD2_IS_PATCH_13 1
typedef unsigned char byte, Bool;
typedef int qboolean;
enum { ERR_DROP = 1 };
typedef struct gameState_t gameState_t;
typedef struct parseInfo_t parseInfo_t;
typedef struct ParseThreadInfo ParseThreadInfo;
typedef struct token_s token_t;
typedef struct pc_token_s pc_token_t;
typedef struct cinematics_t cinematics_t;
#include "outside_types.h"

static jmp_buf refused;
static void Com_Error(int code, const char *text, ...) { longjmp(refused, 1); }
#define REFUSED(call) (setjmp(refused) ? 1 : ((call), 0))
static void I_strncpyz(char *to, const char *from, int size)
{
    strncpy(to, from, size - 1);
    to[size - 1] = 0;
}

/* What arrives: numbers in order, and one text. */
typedef struct { const int *numbers; const char *text; } msg_t;
static int next(msg_t *msg) { return *msg->numbers++; }
#define MSG_ReadByte next
#define MSG_ReadShort next
#define MSG_ReadBits(msg, bits) next(msg)
#define MSG_ReadBigString(msg) ((char *)(msg)->text)
#define MSG_ReadString(msg) ((char *)(msg)->text)
typedef struct { int number; } entityState_t;
#define MSG_ReadDeltaEntity(msg, from, to, number) (*(to) = *(from))

typedef struct { gameState_t gameState; entityState_t entityBaselines[1024]; } clientActive_t;
static clientActive_t *cl, *game;
#define CL_LOCAL game
#define CL_SystemInfoChanged() ((void)0)
static const char *arguments[3];
#define Cmd_Argv(at) arguments[at]
typedef struct { void *bytes; } LargeLocal;
#define LargeLocal_LargeLocal(local, size) ((local)->bytes = malloc(size))
#define LargeLocal_GetBuf(local) ((local)->bytes)
#define ZN10LargeLocalD1Ev(local) free((local)->bytes)

/* The list of servers on the local network. */
typedef struct { int type; unsigned short port; } netadr_t;
typedef struct { netadr_t adr; int start, time; char info[1024]; } ping_t;
typedef struct {
    netadr_t adr;
    char hostName[32], mapName[32], game[24], gameType[16];
    int minPing, maxPing, ping, requestCount, clients, maxClients, consoleDisabled;
    byte netType;
} serverInfo_t;
typedef struct { int pingUpdateSource, numlocalservers; serverInfo_t localServers[128]; } clientStatic_t;
static ping_t imp_cl_pinglist[16];
static clientStatic_t imp_cls[1];
static char localServerRuns[128][17];
static size_t printed;
static const char *Info_ValueForKey(const char *info, const char *key) { return !strcmp(key, "protocol") ? "118" : ""; }
#define Info_SetValueForKey(...) ((void)0)
#define CL_SetServerInfoByAddress(...) ((void)0)
#define NET_CompareAdr(a, b) 0
#define NET_AdrToString(address) ""
#define Dvar_GetString(name) ""
#define Com_DPrintf(...) ((void)0)
#define va(...) ""
static void Com_Printf(const char *format, const char *address, const char *info) { printed = strlen(info); }

/* Words of a script, and of a menu file. */
static ParseThreadInfo g_parse[1];
typedef struct { int unused; } source_t;
static source_t menu, *sourceFiles[64] = {0, &menu};
static token_t word;
static int PC_ReadToken(source_t *source, token_t *token) { *token = word; return 1; }
static void StripDoubleQuotes(char *string) {}

static cinematics_t cin;

#include "outside_source.h"

static char *text(size_t length, char letter)
{
    char *bytes = malloc(length + 1);
    memset(bytes, letter, length);
    bytes[length] = 0;
    return bytes;
}

int main(void)
{
    cl = game = calloc(1, sizeof *cl);

    /* The number of a setting is a signed 16-bit value. */
    static const int good[] = {2, 5, 3, 7, 7}, below[] = {2, -1, 7}, far[] = {2, -32768, 7}, above[] = {2, 0x800, 7};
    static const int baseline[] = {3, 0x400, 7}, baselineBelow[] = {3, -1, 7};
    readGamestate(&(msg_t){good, "name"});
    assert(!strcmp(cl->gameState.stringData + cl->gameState.stringOffsets[5], "name"));
    const int *bad[] = {below, far, above, baseline, baselineBelow};
    for (unsigned i = 0; i < sizeof bad / sizeof *bad; i++) assert(REFUSED(readGamestate(&(msg_t){bad[i], "name"})));

    /* All settings together may be 131,072 characters, not 16,000. */
    char *part = text(1000, 'a'), number[8];
    arguments[2] = part;
    int fits = 0;
    for (arguments[1] = number; fits < 2048; fits++) {
        snprintf(number, sizeof number, "%d", 6 + fits);
        if (REFUSED(CL_ConfigstringModified())) break;
        assert(!strcmp(cl->gameState.stringData + cl->gameState.stringOffsets[6 + fits], part));
    }
    assert(fits == (MAX_GAMESTATE_CHARS - 1 - 5) / 1001 && fits > 100);
    arguments[1] = "-1";
    assert(REFUSED(CL_ConfigstringModified()));
    arguments[1] = "2048";
    assert(REFUSED(CL_ConfigstringModified()));

    /* A server's answer that fills the whole line still gets its line end. */
    static const size_t answers[] = {1, 2, 1022, 1023, 5000};
    for (unsigned i = 0; i < sizeof answers / sizeof *answers; i++) {
        char *answer = text(answers[i], 'b');
        memset(imp_cls, 0, sizeof imp_cls);
        CL_ServerInfoPacket((netadr_t){4, 28960}, &(msg_t){0, answer}, 0);
        assert(printed == (answers[i] > 1023 ? 1023 : answers[i]) + 1);
        free(answer);
    }

    /* A word longer than its buffer is cut, in each kind of word. */
    static const char letters[] = {'c', '7'};
    parseInfo_t *info = &g_parse[0].parseInfo[0];
    for (int spaces = 0; spaces < 2; spaces++) for (unsigned i = 0; i < sizeof letters; i++)
        for (size_t length = 1020; length < 5000; length += length < 1030 ? 1 : 990) {
            char *file = text(length, letters[i]);
            const char *at = file;
            info->spaceDelimited = spaces;
            info->lines = 77;
            Com_ParseExt(&at, 1);
            assert(strlen(info->token) == (length > 1023 ? 1023 : length) && at == file + length);
            assert(info->lines == 77 && info->spaceDelimited == spaces);
            free(file);
        }

    /* Words of a menu joined into one text, and a word that fills its buffer to the last byte. */
    token_t *joined = calloc(1, sizeof *joined);
    token_t second = {.type = 4}, first = {.type = 4, .next = &second};
    memset(first.string, 'd', 1000), memset(second.string, 'e', 1000);
    PC_StringizeTokens(&first, joined);
    assert(strlen(joined->string) == 1023 && joined->type == 1 && !joined->subtype && !joined->next);
    memset(word.string, 'f', sizeof word.string);
    word.type = 4;
    pc_token_t *shown = calloc(1, sizeof *shown);
    assert(PC_ReadTokenHandle(1, shown) && strlen(shown->string) == 1023 && shown->type == 4);

    /* A film names its own size, and where in the picture each piece is copied from. */
    assert(RoQ_ImageSize(512, 512, 4) && !RoQ_ImageSize(640, 480, 4) && !RoQ_ImageSize(65528, 65528, 4));
    assert(!RoQ_ImageSize(512, 512, 3));
    byte *status[6] = {cin.linbuf + 4096}, packet[] = {0, 0x40, 9}; /* one block of 8 x 8, moved by entry 9 */
    memcpy(cin.file, packet, sizeof packet);
    assert(RoQ_ValidateVQ(status, cin.file, 64));
    cin.mcomp[9] = -4097u;
    assert(!RoQ_ValidateVQ(status, cin.file, 64));
    cin.mcomp[9] = sizeof cin.linbuf;
    assert(!RoQ_ValidateVQ(status, cin.file, 64));
    assert(!RoQ_ValidateVQ(status, (byte *)(&cin + 1) - 1, 64)); /* the packet ends within a number */

    free(part), free(joined), free(shown), free(cl);
    puts("PASS numbers and lengths a server or its files choose");
    return 0;
}
