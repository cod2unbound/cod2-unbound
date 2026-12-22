/* A server that a player reaches on two networks, on the local list. Production
 * SVC_Info answers and production CL_ServerInfoPacket lists the answers; q_shared.c
 * and net_hardening.c are whole files. A second program start is a second process. */
#include "common_types.h"
#include "PC/qcommon/net_hardening.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

serverStatic_t svs;
static client_t clients[4];
clientStatic_t cls;
static ping_t pings[16];
void *imp_cls = &cls, *imp_cl_pinglist = pings;
static dvar_t zero, four = { .current.integer = 4 }, host = { .current.string = "Local" }, map = { .current.string = "mp_toujane" };
const dvar_t *sv_privateClients = &zero, *sv_maxclients = &four, *sv_hostname = &host, *sv_mapname = &map, *sv_gametype = &map;
const dvar_t *sv_pure = &zero, *sv_minPing = &zero, *sv_maxPing = &zero, *sv_allowAnonymous = &zero;
const dvar_t *sv_disableClientConsole = &zero, *com_dedicated = &zero, *sv_voice = &zero, *sv_punkbuster = &zero;
static int serverIwds;
void *imp_fs_numServerIwds = &serverIwds;
static const char *challenge = "xxx", *game = "";
static char answer[2048];

enum { SV_MAX_CHALLENGE = 128 };
char *SV_Cmd_Argv(int i) { return (char *)(i == 1 ? challenge : ""); }
int SV_Cmd_Argc(void) { return 0; }
void SV_Cmd_TokenizeString(const char *s) { (void)s; }
qboolean FS_iwIwd(char *iwd, char *base) { (void)iwd; (void)base; return 1; }
const char *Dvar_GetString(const char *name) { return !strcmp(name, "fs_game") ? game : ""; }
int Dvar_GetInt(const char *name) { (void)name; return 0; }
static va_info_t vaInfo;
void *Sys_GetValue(int key) { (void)key; return &vaInfo; }
void Com_Printf(const char *fmt, ...) { (void)fmt; }
void Com_DPrintf(const char *fmt, ...) { (void)fmt; }
void Com_Error(errorParm_t code, const char *fmt, ...) { (void)code; fprintf(stderr, "Com_Error: %s\n", fmt); abort(); }
int Cod2x_ConnectProtocol(int protocol) { return protocol == 118; }
Bool NET_OutOfBandPrint(netsrc_t sock, netadr_t to, const char *text)
{ (void)sock; (void)to; snprintf(answer, sizeof(answer), "%s", text); return 1; }
qboolean NET_CompareAdr(netadr_t a, netadr_t b) { return !memcmp(a.ip, b.ip, 4) && a.port == b.port; }
const char *NET_AdrToString(netadr_t adr) { (void)adr; return ""; }
void CL_SetServerInfoByAddress(netadr_t from, const char *info, int ping) { (void)from; (void)info; (void)ping; }
static const char *reading;
char *MSG_ReadString(msg_t *msg) { const char *now = reading; (void)msg; reading = ""; return (char *)now; }

char *Info_ValueForKey(const char *s, const char *key);
void Info_SetValueForKey(char *s, const char *key, const char *value);
void I_strncpyz(char *dest, const char *src, int destsize);
void I_strncat(char *dest, int size, const char *src);
char *va(const char *format, ...);

#include "server_twice_source.h"

static int failures;
#define CHECK(x) do { if (!(x)) { printf("FAIL server_twice: line %d: %s\n", __LINE__, #x); ++failures; } } while (0)

static netadr_t Address(int last)
{
    netadr_t adr = { .type = NA_IP, .ip = { 192, 0, 2, (byte)last }, .port = 28960 };
    return adr;
}
static const char *Ask(void)
{
    answer[0] = '\0';
    svs.time += 1000;
    SVC_Info(Address(200));
    CHECK(!strncmp(answer, "infoResponse\n", 13));
    return answer + 13;
}
static void Answer(int address, const char *info)
{
    msg_t msg = { 0 };

    reading = info;
    CL_ServerInfoPacket(Address(address), &msg, 0);
}
static void Clear(void) { memset(&cls, 0, sizeof(cls)); }

int main(int argc, char **argv)
{
    char one[2048], other[2048], name[2048], bare[] = "\\protocol\\118\\hostname\\Local";
    char again[1100];
    const char *run;
    FILE *pipe_;
    int length, plain;

    if (argc > 1) {
        printf("%s", NetHardening_RunValue());
        return 0;
    }
    snprintf(again, sizeof(again), "'%s' value", argv[0]);
    svs.clients = clients;
    snprintf(one, sizeof(one), "%s", Ask());
    CHECK(!strcmp(one, Ask()));
    run = strstr(one, "\\run\\");
    CHECK(run && strlen(run) == 21 && strspn(run + 5, "0123456789abcdef") == 16);

    /* Another start of the same server: another value. */
    pipe_ = popen(again, "r");
    CHECK(pipe_ && fread(other, 1, 16, pipe_) == 16 && strncmp(other, run + 5, 16));
    pclose(pipe_);

    /* One server, two networks: once, at the address that answered first. */
    Answer(1, one);
    Answer(2, one);
    Answer(1, one);
    CHECK(cls.numlocalservers == 1 && cls.localServers[0].adr.ip[3] == 1);

    /* Two servers with the same name and map stay two. */
    snprintf(other, sizeof(other), "%s", one);
    other[strlen(other) - 1] ^= 1;
    Answer(3, other);
    CHECK(cls.numlocalservers == 2);

    /* Without a value, or with one of another shape: listed as before. */
    Clear();
    Answer(1, bare);
    Answer(2, bare);
    Answer(3, "\\protocol\\118\\run\\");
    Answer(4, "\\protocol\\118\\run\\1");
    Answer(5, "\\protocol\\118\\run\\1");
    Answer(6, "\\protocol\\118\\run\\0123456789abcdef0123456789abcdef");
    Answer(7, "\\protocol\\118\\run\\0123456789abcdef0123456789abcdef");
    CHECK(cls.numlocalservers == 7);

    /* A list asked for again starts empty: what the last one held does not count. */
    Clear();
    Answer(2, one);
    CHECK(cls.numlocalservers == 1 && cls.localServers[0].adr.ip[3] == 2);
    Clear();
    Answer(1, bare);
    Answer(2, one);
    Answer(3, one);
    CHECK(cls.numlocalservers == 2);

    /* Long names: the value goes last, whole or not at all, and never costs another key.
     * (A name that does not fit by itself is left out, and there is room again.) */
    for (length = 0, plain = 0; length < 1100; ++length) {
        memset(name, 'n', length);
        name[length] = '\0';
        host.current.string = name;
        Ask();
        CHECK(strlen(answer) < 1024);
        run = strstr(answer, "\\run\\");
        if (run)
            CHECK(strlen(run) == 21 && strlen(answer) + 10 < 1024 && strstr(answer, "\\voice\\0"));
        else
            plain = 1;
    }
    CHECK(plain);
    return failures != 0;
}
