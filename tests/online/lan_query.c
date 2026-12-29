/* Where the LAN server list's query goes, for a stand-in list of interfaces. */
#include "common_types.h"
#include "imports.h"
#include <arpa/inet.h>
#include <assert.h>
#include <errno.h>
#include <ifaddrs.h>
#include <net/if.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>

static int test_getifaddrs(struct ifaddrs **list);
static void test_freeifaddrs(struct ifaddrs *list);
static ssize_t test_sendto(int fd, const void *data, size_t size, int flags, const struct sockaddr *to, socklen_t length);
#define getifaddrs test_getifaddrs
#define freeifaddrs test_freeifaddrs
#define sendto test_sendto

/* Exercise the Windows client socket lifecycle with no actual network. */
#undef COD2_CLIENT_AUTOBIND
#define COD2_CLIENT_AUTOBIND 1
static int binds, reads;
static struct sockaddr_in boundAddress;
static int test_bind(int fd, const struct sockaddr *address, socklen_t len)
{
    assert(fd == 5 && len == sizeof(boundAddress));
    memcpy(&boundAddress, address, len);
    ++binds;
    return 0;
}
#define bind test_bind
#define socket(domain, type, protocol) 5
#define setsockopt(fd, level, option, data, size) 0
#define recvfrom(fd, data, size, flags, from, len) (++reads, errno = 10035, -1)

static clientStatic_t test_client;
#undef cls
#define cls test_client
void CL_Netchan_SendOOBPacket(int length, const void *data, netadr_t to);
void Com_Memset(void *to, const int value, int size) { memset(to, value, (size_t)size); }
#include "lan_query_source.h"
#undef getifaddrs
#undef freeifaddrs
#undef sendto
#undef bind
#undef socket
#undef setsockopt
#undef recvfrom

static int printed;
void Com_Printf(const char *fmt, ...) { printed += !strncmp(fmt, "Sys_SendPacket", 14); }
void Com_Error(int code, const char *fmt, ...) { (void)code; (void)fmt; abort(); }
static dvar_t disabled, number, address;
static const char *selected = "localhost";
static int selectedPort = 28960;
const dvar_t *Dvar_RegisterBool(const char *name, qboolean value, int flags)
{ (void)name; (void)flags; assert(!value); return &disabled; }
const dvar_t *Dvar_RegisterString(const char *name, const char *value, int flags)
{ (void)flags; address.current.string = !strcmp(name, "net_ip") ? selected : value; return &address; }
const dvar_t *Dvar_RegisterInt(const char *name, int value, int min, int max, int flags)
{
    (void)min; (void)max; (void)flags;
    number.current.integer = !strcmp(name, "net_port") ? selectedPort : value;
    return &number;
}
void Dvar_SetInt(const dvar_t *dvar, int value) { assert(dvar == &number); selectedPort = value; }
const char *NET_AdrToString(netadr_t adr) { (void)adr; return ""; }
int WSAStartup(int version, void *data) { (void)version; (void)data; return 0; }
int WSAGetLastError(void) { return errno; }
int closesocket(int s) { (void)s; return 0; }
int ioctlsocket(int s, long cmd, unsigned long *argp) { (void)s; (void)cmd; (void)argp; return 0; }
qboolean I_isdigit(int c) { return c >= '0' && c <= '9'; }
int I_stricmp(const char *a, const char *b) { return strcasecmp(a, b); }

void CL_Netchan_SendOOBPacket(int length, const void *data, netadr_t to)
{
    assert(length == 15 && !memcmp(data, "\xff\xff\xff\xff" "getinfo xxx", 15));
    assert(to.type == NA_BROADCAST);
    Sys_SendPacket(length, data, to);
}

/* The stand-in interfaces and the addresses the query reached. */
typedef struct { const char *address, *broadcast; unsigned flags; } nic_t;
static struct ifaddrs entries[16];
static struct sockaddr_in addresses[16], broadcasts[16];
static int listFails, listed, freed, sendFails, localInterfaces;
static struct { char address[16]; int count; } sent[32];
static int sentKinds;

static int test_getifaddrs(struct ifaddrs **list)
{
    if (localInterfaces) return getifaddrs(list);
    listed++;
    *list = entries[0].ifa_name ? entries : NULL;
    return listFails ? -1 : 0;
}

static void test_freeifaddrs(struct ifaddrs *list) { if (localInterfaces) freeifaddrs(list); else freed++; }

static ssize_t test_sendto(int fd, const void *data, size_t size, int flags, const struct sockaddr *to, socklen_t length)
{
    const struct sockaddr_in *target = (const struct sockaddr_in *)to;
    const char *text = inet_ntoa(target->sin_addr);
    int i;
    (void)data; (void)flags; (void)length;
    assert(fd == 5 && size == 15);
    assert(ntohs(target->sin_port) >= 28960 && ntohs(target->sin_port) < 28992);
    for (i = 0; i < sentKinds && strcmp(sent[i].address, text); i++) { }
    if (i == sentKinds)
        strcpy(sent[sentKinds++].address, text);
    sent[i].count++;
    if (sendFails && strcmp(text, "255.255.255.255")) {
        errno = EHOSTUNREACH;
        return -1;
    }
    return (ssize_t)size;
}

static int failures;
static void test_check(const char *name, const nic_t *nics, int count, const char *const *want, int wanted)
{
    int i, ok;
    memset(entries, 0, sizeof(entries));
    memset(sent, 0, sizeof(sent));
    sentKinds = listed = freed = printed = 0;
    for (i = 0; i < count; i++) {
        addresses[i] = broadcasts[i] = (struct sockaddr_in){ .sin_family = AF_INET };
        addresses[i].sin_addr.s_addr = inet_addr(nics[i].address);
        broadcasts[i].sin_addr.s_addr = inet_addr(nics[i].broadcast);
        entries[i].ifa_name = "test";
        entries[i].ifa_flags = nics[i].flags;
        entries[i].ifa_addr = (struct sockaddr *)&addresses[i];
        entries[i].ifa_dstaddr = (struct sockaddr *)&broadcasts[i];
        entries[i].ifa_next = i + 1 < count ? &entries[i + 1] : NULL;
    }
    ip_socket = 5;
    CL_LocalServers_f();
    /* The general address always comes first, and each address gets as many queries. */
#if defined(COD2_CODX) && COD2_CODX
    assert(sent[0].count == 64);
#else
    assert(sent[0].count == 8);
#endif
    ok = sentKinds == wanted + 1 && !strcmp(sent[0].address, "255.255.255.255") && listed == 1 &&
         freed == !listFails && !printed;
    for (i = 0; ok && i < wanted; i++)
        ok = !strcmp(sent[i + 1].address, want[i]) && sent[i + 1].count == sent[0].count;
    printf("%s lan_query: %s (%d addresses)\n", ok ? "PASS" : "FAIL", name, sentKinds);
    failures += !ok;
}

static void outbound_client(void)
{
    netadr_t peer = { .type = NA_IP, .ip = {127, 0, 0, 1}, .port = htons(28960) };
    msg_t message = {0};
    NET_Init();
    assert(ip_socket == 5 && !binds && waitingForSend);
    assert(!Sys_GetPacket(&peer, &message) && !reads);
    assert(Sys_SendPacket(15, "outbound packet", peer));
    assert(!waitingForSend && !binds);
    assert(!Sys_GetPacket(&peer, &message) && reads == 1);
    NET_SetHosting(1);
    assert(binds == 1 && !waitingForSend && ntohs(boundAddress.sin_port) == 28960);
    NET_SetHosting(1);
    assert(binds == 1);
    NET_SetHosting(0);
    assert(binds == 1 && waitingForSend);
    NET_Config(0);
    selected = "127.0.0.1";
    selectedPort = 28961;
    NET_Config(1);
    assert(binds == 2 && !waitingForSend && boundAddress.sin_addr.s_addr == inet_addr(selected) && ntohs(boundAddress.sin_port) == 28961);
    NET_SetHosting(1);
    NET_SetHosting(0);
    assert(binds == 2);
    NET_Config(0);
    puts("PASS outbound UDP, listen server, return to client and explicit loopback bind");
}

int main(void)
{
    outbound_client();
    enum { lan = IFF_UP | IFF_BROADCAST };
    const nic_t two[] = { { "192.168.1.5", "192.168.1.255", lan }, { "10.1.2.3", "10.1.3.255", lan } };
    const nic_t same[] = { two[0], { "192.168.1.6", "192.168.1.255", lan }, two[1] };
    const nic_t skipped[] = {
        { "127.0.0.1", "127.255.255.255", lan | IFF_LOOPBACK },
        { "10.8.0.2", "10.8.0.1", lan | IFF_POINTOPOINT },
        { "10.9.0.2", "10.9.0.255", IFF_BROADCAST },
        { "10.10.0.2", "10.10.0.255", IFF_UP },
        { "10.11.0.2", "10.11.0.2", lan },
        { "10.12.0.2", "255.255.255.255", lan },
        two[1] };
    const char *const twoWanted[] = { "192.168.1.255", "10.1.3.255" };
    nic_t many[10];
    char text[10][2][16];
    const char *manyWanted[8];
    int i;

    for (i = 0; i < 10; i++) {
        snprintf(text[i][0], 16, "172.16.%d.1", i);
        snprintf(text[i][1], 16, "172.16.%d.255", i);
        many[i] = (nic_t){ text[i][0], text[i][1], lan };
        if (i < 8)
            manyWanted[i] = text[i][1];
    }
    test_check("no interface", NULL, 0, NULL, 0);
    test_check("one interface", two, 1, twoWanted, 1);
    test_check("two interfaces", two, 2, twoWanted, 2);
    test_check("two addresses on one network", same, 3, twoWanted, 2);
    test_check("loopback, point to point, down and unusable interfaces", skipped, 7, twoWanted + 1, 1);
    test_check("more than eight interfaces", many, 10, manyWanted, 8);
    sendFails = 1;
    test_check("a network that cannot be reached", two, 2, twoWanted, 2);
    sendFails = 0;
    listFails = 1;
    test_check("the interfaces cannot be listed", two, 2, NULL, 0);
    /* Optional single-machine check. Read real interfaces but still intercept every send. */
    if (getenv("COD2_TEST_LAN_INTERFACES")) {
        struct ifaddrs *all;
        localInterfaces = 1;
        listFails = sentKinds = 0;
        memset(sent, 0, sizeof(sent));
        CL_LocalServers_f();
        assert(getifaddrs(&all) == 0);
        for (i = 1; i < sentKinds; ++i) {
            struct ifaddrs *entry;
            for (entry = all; entry; entry = entry->ifa_next) {
                if (entry->ifa_addr && entry->ifa_addr->sa_family == AF_INET && entry->ifa_broadaddr &&
                    ((struct sockaddr_in *)entry->ifa_broadaddr)->sin_addr.s_addr == inet_addr(sent[i].address))
                    break;
            }
            assert(entry && sent[i].count == sent[0].count);
            printf("LAN destinations before send: %s (%d queries)\n", entry->ifa_name, sent[i].count);
        }
        freeifaddrs(all);
    }
    return failures != 0;
}
