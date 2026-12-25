/* Between "download <file>" and the server's answer nothing else may reach the server: it disguises the answer
 * with the last command it has, and the relay reads a web address only under that request. The engine's own code
 * writes the player's packets here, and its own server code reads them and disguises the answers.
 *
 * tests/browser/server_downloads.py builds this for both editions, takes file_request_source.h out of
 * cl_main_mp.c and gives the answers to the real relay.
 * file_request <challenge> <file> <web address> <size> */
#define FILE_REQUEST 1
#define main goodbye
#include "goodbye.c"
#undef main

extern void SV_Netchan_Transmit(client_t *client, int length, byte *data);
extern void CL_Netchan_Decode(byte *data, int size);
extern void CL_WritePacket(void);
extern void MSG_WriteByte(msg_t *msg, int value);
extern void MSG_WriteShort(msg_t *msg, int value);
extern void MSG_WriteLong(msg_t *msg, int value);
extern void MSG_WriteString(msg_t *msg, const char *text);
extern int MSG_WriteBitsCompress(const byte *from, byte *to, int size);

static clientConnection_t *clc = clientConnections;
int cod2_native_trace_enabled;
static int modifiedFlags;
void *imp_dvar_modifiedFlags = &modifiedFlags;
static char settings[256];
char *Dvar_InfoString(int flag) { check(flag == 2); return settings; }
char *va(const char *format, ...)
{
    static char text[2048];
    va_list list;
    va_start(list, format);
    vsnprintf(text, sizeof(text), format, list);
    va_end(list);
    return text;
}
static void Com_DPrintf(const char *format, ...) { (void)format; }
#define I_strncpyz(to, from, size) snprintf(to, size, "%s", from)
#define DL_CancelDownload() ((void)0)
void Cod2x_ZpamDirectEnd(int cancelled) { (void)cancelled; }
#define CL_Cod2xDirectDownload(local, remote) 0
#include "cl_main_mp/01.inc"
#include "file_request_source.h"

static char said[4096]; /* Every command the server took, in order. */
static void hear(const char *text) { strcat(strcat(said, text), "|"); }

/* A frame of the game: changed settings, then a packet. */
static void turn(int lost)
{
    ++frame;
    cls.realtime += 50;
    sendSettings();
    pendingCount = 0;
    CL_WritePacket();
    for (int i = 0; i < pendingCount && !lost; ++i) {
        check(reads(&server, pending[i].data, pending[i].size));
        strcpy(server.lastClientCommandString, lastText);
    }
}

static void set(const char *text)
{
    snprintf(settings, sizeof(settings), "%s", text);
    modifiedFlags |= 2;
}

/* The server says something: a web address, a block of a file, or nothing new. `shown`: for the relay. */
enum { NOTHING, ADDRESS, BLOCK };
static void answer(int what, const char *url, int size, int shown)
{
    byte plain[2048], data[2048], got[4096];
    msg_t msg, body;
    MSG_Init(&msg, plain, sizeof(plain));
    if (what) MSG_WriteByte(&msg, 5);
    if (what == ADDRESS) {
        MSG_WriteShort(&msg, -1);
        MSG_WriteString(&msg, url);
        MSG_WriteLong(&msg, size);
        MSG_WriteLong(&msg, 1);
    } else if (what == BLOCK) {
        MSG_WriteShort(&msg, 0);
        MSG_WriteLong(&msg, 0);
        MSG_WriteShort(&msg, 0);
    }
    MSG_WriteByte(&msg, 7);
    memcpy(data, &server.lastClientCommand, 4);
    pendingCount = 0;
    SV_Netchan_Transmit(&server, 4 + MSG_WriteBitsCompress(plain, data + 4, msg.cursize), data);
    check(pendingCount == 1);
    if (shown) {
        for (int i = 0; i < pending[0].size; ++i) printf("%02x", pending[0].data[i]);
        puts("");
    }
    /* CL_PacketEvent and CL_ParseDownload. */
    MSG_Init(&body, got, sizeof(got));
    memcpy(got, pending[0].data, body.cursize = pending[0].size);
    check(Netchan_Process(&connection->netchan, &body));
    connection->serverMessageSequence = *(int *)got;
    connection->reliableAcknowledge = MSG_ReadLong(&body);
    CL_Netchan_Decode(got + body.readcount, body.cursize - body.readcount);
    byte read[4096] = {0};
    MSG_ReadBitsCompress(got + body.readcount, read, body.cursize - body.readcount);
    check(!memcmp(read, plain, msg.cursize));
    if (what) Host_FileAnswered(connection);
}

static void meet(int challenge)
{
    netadr_t address = {.type = NA_IP, .ip = {198, 51, 100, 7}, .port = serverPort};
    Host_DownloadDisconnect();
    memset(connection, 0, sizeof(*connection));
    memset(&player, 0, sizeof(player));
    memset(&server, 0, sizeof(server));
    said[0] = lastText[0] = 0;
    modifiedFlags = 0;
    connection->state = CA_CONNECTED;
    connection->challenge = server.challenge = challenge;
    connection->netchan.outgoingSequence = server.netchan.outgoingSequence = 1;
    connection->netchan.remoteAddress = connection->serverAddress = server.netchan.remoteAddress = address;
    server.netchan.sock = NS_SERVER;
    player.serverId = serverId = 16;
    set("\\rate\\5000\\snaps\\20\\name\\Pat");
    turn(0);
    answer(NOTHING, "", 0, 0);
    check(!strcmp(said, "userinfo \"\\rate\\5000\\snaps\\20\\name\\Pat\"|"));
    said[0] = 0;
}

int main(int count, char **words)
{
    char asked[256], after[1024];
    check(count == 5);
    int challenge = atoi(words[1]), size = atoi(words[4]);
    const char *file = words[2], *url = words[3];
    one.current.integer = 1;
    heard = hear;
    cls.realtime = 5000;
    snprintf(asked, sizeof(asked), "download %s|", file);

    /* A new player joins a match in competitive mode: the server's settings raise two of the player's own in the
     * frame after the request. The first answer is lost on its way, and the player changes the name meanwhile. */
    meet(challenge);
    CL_BeginDownload(file, file);
    set("\\rate\\25000\\snaps\\40\\name\\Pat");
    turn(1);
    turn(0);
    answer(NOTHING, "", 0, 0);
    turn(0);
    set("\\rate\\25000\\snaps\\40\\name\\Sam");
    CL_AddReliableCommand("say hello");
    turn(0);
    answer(ADDRESS, url, size, 1);
    check(!strcmp(said, asked));
    /* Nothing is lost: all of it follows the answer, once, the settings as they are now. */
    CL_AddReliableCommand("wwwdl ack");
    turn(0);
    turn(0);
    snprintf(after, sizeof(after), "%ssay hello|wwwdl ack|userinfo \"%s\"|", asked, settings);
    check(!strcmp(said, after));
    answer(NOTHING, "", 0, 0);

    /* The next file of the round, while the server still repeats the end of the last one. */
    said[0] = 0;
    CL_AddReliableCommand("wwwdl done");
    CL_BeginDownload(file, file);
    set("\\name\\Kim");
    answer(BLOCK, "", 0, 0);
    turn(0);
    turn(0);
    snprintf(after, sizeof(after), "wwwdl done|%s", asked);
    check(!strcmp(said, after));
    answer(ADDRESS, url, size, 1);
    turn(0);
    strcat(after, "userinfo \"\\name\\Kim\"|");
    check(!strcmp(said, after));

    /* A server that sends the file itself has answered too. */
    meet(challenge);
    CL_BeginDownload(file, file);
    set("\\name\\Lou");
    turn(0);
    check(!strcmp(said, asked));
    answer(BLOCK, "", 0, 0);
    turn(0);
    check(strstr(said, "|userinfo \"\\name\\Lou\"|"));

    /* The game state comes twice, and the file is asked for again. */
    meet(challenge);
    CL_BeginDownload(file, file);
    set("\\name\\Ann");
    turn(0);
    CL_ClearStaticDownload();
    CL_BeginDownload(file, file);
    turn(0);
    snprintf(after, sizeof(after), "%s%s", asked, asked);
    check(!strcmp(said, after));
    answer(ADDRESS, url, size, 1);

    /* The attempt ends: given up, no file needed any more, or left for another server. */
    for (int how = 0; how < 3; ++how) {
        meet(challenge);
        CL_BeginDownload(file, file);
        set("\\name\\Eli");
        turn(0);
        check(!strcmp(said, asked));
        if (how == 0) CL_ClearStaticDownload();
        else if (how == 1) connection->state = CA_LOADING;
        else Host_DownloadDisconnect(), CL_AddReliableCommand("disconnect");
        turn(0);
        check(strstr(said, how < 2 ? "|userinfo \"\\name\\Eli\"|" : "|disconnect|"));
    }

    /* The goodbye for a page that closes now says all of it. */
    meet(challenge);
    CL_BeginDownload(file, file);
    CL_AddReliableCommand("say hello");
    turn(0);
    check(!strcmp(said, asked));
    run = 1;
    Web_KeepGoodbye();
    run = 0;
    check(kept.size && reads(&server, kept.data, kept.size) && !strcmp(lastText, "disconnect"));

    /* A script that changes the name in every frame, or talks in every frame, can't end the connection. */
    meet(challenge);
    CL_BeginDownload(file, file);
    for (int i = 0; i < 300; ++i) {
        set(i & 1 ? "\\name\\One" : "\\name\\Two");
        turn(0);
        check(!strcmp(said, asked));
    }
    for (int i = 0; i < 300; ++i) {
        said[0] = 0;
        CL_AddReliableCommand("say hello");
        turn(0);
        answer(NOTHING, "", 0, 0);
    }
    return 0;
}
