/* SV_DirectConnect (src/PC/server_mp/sv_client_mp.c), compiled from the whole
 * production file:
 *  - Reserved slots: with no private password set, the empty "password" every
 *    client sends matched it, so anyone could take the reserved slots. Now
 *    only the right, non-empty password does.
 *  - One unfinished connection per address: a second connection from an
 *    address whose first one has not finished connecting is refused, unless
 *    the first is downloading or the address is on the local network. Players
 *    who reconnect, and players behind one address who are already in the
 *    game, join as before.
 * Engine services the file calls are small stand-ins; any other one aborts. */
#include "common_types.h"
#include "imports.h"
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>

extern void SV_DirectConnect(netadr_t from);

static int failures;

#define CHECK(expr)                                                        \
    do {                                                                   \
        if (!(expr)) {                                                     \
            fprintf(stderr, "%s:%d: failed: %s\n", __FILE__, __LINE__, #expr); \
            ++failures;                                                    \
        }                                                                  \
    } while (0)

serverStatic_t svs;
server_t sv;
void *imp_svs = &svs;
static dvar_t maxClientsDvar, reconnectDvar, minPingDvar, maxPingDvar, privatePasswordDvar, privateClientsDvar;
const dvar_t *sv_maxclients = &maxClientsDvar;
static const dvar_t *reconnectPtr = &reconnectDvar, *minPingPtr = &minPingDvar, *maxPingPtr = &maxPingDvar,
                    *privatePasswordPtr = &privatePasswordDvar, *privateClientsPtr = &privateClientsDvar;
void *imp_sv_reconnectlimit = &reconnectPtr;
void *imp_sv_minPing = &minPingPtr;
void *imp_sv_maxPing = &maxPingPtr;
void *imp_sv_privatePassword = &privatePasswordPtr;
void *imp_sv_privateClients = &privateClientsPtr;
void *imp_sv_maxclients = &sv_maxclients;
static dvar_t dedicatedDvar;
static const dvar_t *dedicatedPtr = &dedicatedDvar;
void *imp_com_dedicated = &dedicatedPtr;
static gentity_t entities[64];

static char userinfoArg[1024];
static char lastReply[1024];

void Com_Printf(const char *fmt, ...) { (void)fmt; }
void Com_DPrintf(const char *fmt, ...) { (void)fmt; }
const char *va(const char *fmt, ...)
{
    static char buf[1024];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    return buf;
}
void I_strncpyz(char *dest, const char *src, int destsize) { snprintf(dest, (size_t)destsize, "%s", src); }
char *SV_Cmd_Argv(int i) { return i == 1 ? userinfoArg : (char *)""; }
char *Info_ValueForKey(const char *s, const char *key)
{
    static char value[256];
    size_t keyLen = strlen(key);
    const char *p = s;

    while (*p == '\\') {
        const char *k = ++p;
        const char *v;
        size_t n;
        while (*p && *p != '\\')
            ++p;
        if (!*p)
            break;
        v = ++p;
        while (*p && *p != '\\')
            ++p;
        if ((size_t)(v - 1 - k) == keyLen && !strncmp(k, key, keyLen)) {
            n = (size_t)(p - v) < sizeof(value) - 1 ? (size_t)(p - v) : sizeof(value) - 1;
            memcpy(value, v, n);
            value[n] = '\0';
            return value;
        }
    }
    value[0] = '\0';
    return value;
}
qboolean NET_CompareBaseAdr(netadr_t a, netadr_t b)
{
    return a.type == b.type && !memcmp(a.ip, b.ip, 4);
}
qboolean NET_CompareAdr(netadr_t a, netadr_t b)
{
    return NET_CompareBaseAdr(a, b) && a.port == b.port;
}
qboolean NET_IsLocalAddress(netadr_t a) { return a.type == NA_LOOPBACK; }
qboolean Sys_IsLANAddress(netadr_t a) { return a.type == NA_LOOPBACK || (a.type == NA_IP && a.ip[0] == 192); }
const char *NET_AdrToString(netadr_t a)
{
    (void)a;
    return "address";
}
Bool NET_OutOfBandPrint(netsrc_t sock, netadr_t adr, const char *data)
{
    (void)sock;
    (void)adr;
    snprintf(lastReply, sizeof(lastReply), "%s", data);
    return 1;
}
gentity_t *SV_GentityNum(int num) { return &entities[num]; }
unsigned int Scr_AllocArray(void) { return 1; }
void Netchan_Setup(netsrc_t sock, netchan_t *chan, netadr_t adr, int qport)
{
    (void)sock;
    memset(chan, 0, sizeof(*chan));
    chan->remoteAddress = adr;
    chan->qport = qport;
}
const char *ClientConnect(int clientNum, unsigned short scriptId)
{
    (void)clientNum;
    (void)scriptId;
    return NULL;
}
void ClientUserinfoChanged(int clientNum) { (void)clientNum; }
void SV_Heartbeat_f(void) {}
qboolean SV_Loaded(void) { return 0; }
#if HARDENING_CODX
/* Revision 0: a CoD2x server admitting plain 1.3 clients through the stock
   checks, which are the ones under test. */
int Cod2x_ServerGameVersion(void) { return 0; }
#endif
void SV_SetUserinfo(int index, const char *val) { (void)index; (void)val; }
void SV_FreeClientScriptId(client_t *cl) { cl->scriptId = 0; }
void Scr_FreeValue(unsigned int id) { (void)id; }

static netadr_t address(int a, int b, int c, int d, int port)
{
    netadr_t adr;
    memset(&adr, 0, sizeof(adr));
    adr.type = NA_IP;
    adr.ip[0] = (byte)a;
    adr.ip[1] = (byte)b;
    adr.ip[2] = (byte)c;
    adr.ip[3] = (byte)d;
    adr.port = (unsigned short)port;
    return adr;
}

/* A connect as a 1.3 client sends it, after its challenge. Returns the slot
   it got, or -1 with the reply kept in lastReply. */
static int connect_from(netadr_t from, int qport, const char *password)
{
    static int nextChallenge = 1000;
    int challenge = ++nextChallenge;
    int i;

    for (i = 0; i < 1024; ++i) {
        if (!svs.challenges[i].challenge) {
            svs.challenges[i].adr = from;
            svs.challenges[i].challenge = challenge;
            break;
        }
    }
    snprintf(userinfoArg, sizeof(userinfoArg),
             "\\name\\player\\protocol\\118\\challenge\\%d\\qport\\%d%s%s", challenge, qport,
             password ? "\\password\\" : "", password ? password : "");
    lastReply[0] = '\0';
    SV_DirectConnect(from);
    if (strcmp(lastReply, "connectResponse"))
        return -1;
    for (i = 0; i < maxClientsDvar.current.integer; ++i) {
        if (svs.clients[i].state && NET_CompareAdr(svs.clients[i].netchan.remoteAddress, from) &&
            svs.clients[i].netchan.qport == qport)
            return i;
    }
    return -2;
}

static void reset(int maxClients, int privateClients, const char *privatePassword)
{
    memset(svs.clients, 0, 8 * sizeof(client_t));
    memset(svs.challenges, 0, sizeof(svs.challenges));
    maxClientsDvar.current.integer = maxClients;
    privateClientsDvar.current.integer = privateClients;
    privatePasswordDvar.current.string = privatePassword;
    svs.time += 100000;
}

static void test_private_slots(void)
{
    reset(2, 1, "");
    CHECK(connect_from(address(203, 0, 113, 5, 1000), 1, NULL) == 1);
    CHECK(connect_from(address(198, 51, 100, 7, 1000), 2, NULL) == -1);
    CHECK(strstr(lastReply, "EXE_SERVERISFULL") != NULL);
    reset(2, 1, "");
    CHECK(connect_from(address(203, 0, 113, 5, 1000), 1, "") == 1);

    /* With a password set, as before. */
    reset(2, 1, "letmein");
    CHECK(connect_from(address(203, 0, 113, 5, 1000), 1, "letmein") == 0);
    CHECK(connect_from(address(198, 51, 100, 7, 1000), 2, "wrong") == 1);
    reset(2, 1, "letmein");
    CHECK(connect_from(address(203, 0, 113, 5, 1000), 1, NULL) == 1);
    CHECK(connect_from(address(198, 51, 100, 7, 1000), 2, "letmein") == 0);
}

static void test_unfinished_connections(void)
{
    int first;

    reset(8, 0, "");
    first = connect_from(address(203, 0, 113, 5, 1000), 1, NULL);
    CHECK(first == 0);
    /* Same address, another program or port, while the first still connects. */
    CHECK(connect_from(address(203, 0, 113, 5, 1001), 2, NULL) == -1);
    CHECK(strncmp(lastReply, "error\n", 6) == 0);
    /* Other addresses are not affected. */
    CHECK(connect_from(address(198, 51, 100, 7, 1000), 1, NULL) == 1);

    /* Once the first is in the game, the second joins. */
    svs.clients[first].state = 4;
    CHECK(connect_from(address(203, 0, 113, 5, 1001), 2, NULL) == 2);

    /* A first connection that is downloading does not hold the address. */
    reset(8, 0, "");
    first = connect_from(address(203, 0, 113, 5, 1000), 1, NULL);
    snprintf(svs.clients[first].downloadName, sizeof(svs.clients[first].downloadName), "main/zzz_map.iwd");
    CHECK(connect_from(address(203, 0, 113, 5, 1001), 2, NULL) == 1);

    /* The same program reconnecting takes its old slot, as before. */
    reset(8, 0, "");
    first = connect_from(address(203, 0, 113, 5, 1000), 1, NULL);
    svs.time += 10000;
    CHECK(connect_from(address(203, 0, 113, 5, 1000), 1, NULL) == first);

    /* The local network is not limited. */
    reset(8, 0, "");
    CHECK(connect_from(address(192, 168, 1, 5, 1000), 1, NULL) == 0);
    CHECK(connect_from(address(192, 168, 1, 5, 1001), 2, NULL) == 1);
}

int main(void)
{
    svs.clients = calloc(8, sizeof(client_t));
    reconnectDvar.current.integer = 3;
    test_private_slots();
    test_unfinished_connections();
    if (failures) {
        fprintf(stderr, "%d checks failed\n", failures);
        return 1;
    }
    return 0;
}
