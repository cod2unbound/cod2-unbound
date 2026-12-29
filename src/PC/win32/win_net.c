#include "common_types.h"
#include "imports.h"
#include "stubs/gcc40_compat.h"
#include <sys/socket.h>
#include <sys/ioctl.h>
#include <arpa/inet.h>
#include <netdb.h>
#include <unistd.h>
#include <errno.h>
#if COD2_APPLE_SDK && !COD2_WINDOWS_NATIVE
#include <net/if.h>
#include <ifaddrs.h>
#endif

static qboolean usingSocks;
static qboolean networkingEnabled;
#if COD2_CLIENT_AUTOBIND
static qboolean hosting, waitingForSend, automaticPort;
#endif
static const dvar_t *net_noudp;
static const dvar_t *net_noipx;
static const dvar_t *net_socksEnabled;
static const dvar_t *net_socksServer;
static const dvar_t *net_socksPort;
static const dvar_t *net_socksUsername;
static const dvar_t *net_socksPassword;
static struct sockaddr socksRelayAddr;
#if COD2_APPLE_SDK
static int ip_socket = -1;
#else
static int ip_socket;
#endif
static int numIP;
static byte localIP[16][4];
#if COD2_APPLE_SDK
static WSADATA winsockdata;
#else
static char winsockdata[400];
#endif
static qboolean winsockInitialized;
#if COD2_APPLE_SDK
static int socks_socket = -1;
#else
static int socks_socket;
#endif
#if COD2_APPLE_SDK
static int ipx_socket = -1;
#else
static int ipx_socket;
#endif
static char socksBuf[4096];

extern void Com_Printf(const char *fmt, ...);
extern void Com_Error(int code, const char *fmt, ...);
#if COD2_HOSTED
#include "win_net/01.inc"
#else
extern const dvar_t *Dvar_RegisterBool(const char *name, qboolean value, int flags);
extern const dvar_t *Dvar_RegisterString(const char *name, const char *value, int flags);
extern const dvar_t *Dvar_RegisterInt(const char *name, int value, int min, int max, int flags);
#endif
extern void Dvar_SetInt(const dvar_t *dvar, int value);
extern const char *NET_AdrToString(netadr_t adr);
#ifndef _WIN32
extern int WSAStartup(int wVersionRequested, void *lpWSAData);
extern int WSAGetLastError(void);
extern int closesocket(int s);
extern int ioctlsocket(int s, long cmd, unsigned long *argp);
#endif
#if COD2_HOSTED
extern Bool I_isdigit(int c);
#else
extern qboolean I_isdigit(int c);
#endif
extern int I_stricmp(const char *s1, const char *s2);

typedef struct {
#if defined(__APPLE__) || defined(BYTE_MATCH_DARWIN)
    unsigned char sa_len;
    unsigned char sa_family;
#else
    unsigned short sa_family;
#endif
    unsigned short sa_port;
#if COD2_APPLE_SDK
    uint32_t sa_addr;
#else
    unsigned long sa_addr;
#endif
    unsigned char sa_zero[8];
} sockaddr_gen;

qboolean Sys_IsLANAddress(netadr_t adr);
void Sys_ShowIP(void);
static qboolean NET_GetDvars(void);
void NET_Sleep(int msec);
qboolean Sys_StringToAdr(const char *s, netadr_t *a);
qboolean Sys_GetPacket(netadr_t *net_from, msg_t *net_message);
#if COD2_RECONCILED
Bool Sys_SendPacket(int length, const void *data, netadr_t to);
#else
void Sys_SendPacket(int length, const void *data, netadr_t to);
#endif
void NET_OpenIP(void);
void NET_Config(qboolean enableNetworking);
void NET_Init(void);
void NET_Restart(void);

qboolean Sys_IsLANAddress(netadr_t adr)
{
    int i;

    if (adr.type == NA_LOOPBACK || adr.type == NA_BOT) {
        return 1;
    }

    if (adr.type != NA_IP) {
        return 0;
    }

    if (adr.ip[0] == 10) {
        return 1;
    }

    if (adr.ip[0] == 127) {
        return 1;
    }

    if (adr.ip[0] == 169 && adr.ip[1] == 254) {
        return 1;
    }

    if (adr.ip[0] == 172 && (adr.ip[1] & 0xf0) == 16) {
        return 1;
    }

    if (adr.ip[0] == 192 && adr.ip[1] == 168) {
        return 1;
    }

    for (i = 0; i < numIP; i++) {
        if (adr.ip[0] == localIP[i][0] && adr.ip[1] == localIP[i][1] && adr.ip[2] == localIP[i][2]) {
            return 1;
        }
    }

    return 0;
}

#if COD2_APPLE_SDK
#if COD2_WINDOWS_NATIVE
/* Winsock's INTERFACE_INFO. Each address is a union as large as the old IPv6 one. */
typedef struct {
    unsigned int flags;
    struct {
        struct sockaddr_in in;
        byte pad[24 - sizeof(struct sockaddr_in)];
    } address, broadcast, mask;
} netInterfaceInfo_t;
_Static_assert(sizeof(netInterfaceInfo_t) == 76, "INTERFACE_INFO layout");
extern int COD2_WINAPI WSAIoctl(SOCKET s, unsigned long code, void *in, unsigned long inSize, void *out,
                                unsigned long outSize, unsigned long *returned, void *overlapped, void *completion);
#endif

/* Adds an interface's broadcast address once. The general one is always sent. */
static int NET_AddBroadcast(byte (*list)[4], int count, int max, uint32_t address, uint32_t broadcast)
{
    int i;

    if (count >= max || !broadcast || broadcast == 0xFFFFFFFF || broadcast == address) {
        return count;
    }
    for (i = 0; i < count; i++) {
        if (!memcmp(list[i], &broadcast, sizeof(list[i]))) {
            return count;
        }
    }
    memcpy(list[count], &broadcast, sizeof(list[count]));
    return count + 1;
}

/* The system sends 255.255.255.255 out of one interface only. The LAN server
 * list also asks on each active network, at the addresses found here. Returns
 * zero when the interfaces cannot be listed. */
int Sys_GetBroadcastAddresses(byte (*list)[4], int max)
{
    int count = 0;
#if COD2_WINDOWS_NATIVE
    netInterfaceInfo_t interfaces[64];
    unsigned long size = 0;
    unsigned long i;

    /* SIO_GET_INTERFACE_LIST. Its flags: up 1, broadcast 2, loopback 4, point to
     * point 8. Its broadcast field is the general address, so use the mask. */
    if (ip_socket < 0 || WSAIoctl(ip_socket, 0x4004747F, NULL, 0, interfaces, sizeof(interfaces), &size, NULL, NULL) != 0) {
        return 0;
    }
    for (i = 0; i < size / sizeof(interfaces[0]); i++) {
        uint32_t address = interfaces[i].address.in.sin_addr.s_addr;

        if (interfaces[i].address.in.sin_family == AF_INET && (interfaces[i].flags & 15) == 3) {
            count = NET_AddBroadcast(list, count, max, address, address | ~(uint32_t)interfaces[i].mask.in.sin_addr.s_addr);
        }
    }
#else
    struct ifaddrs *interfaces, *entry;

    if (getifaddrs(&interfaces) != 0) {
        return 0;
    }
    for (entry = interfaces; entry; entry = entry->ifa_next) {
        const unsigned int wanted = IFF_UP | IFF_BROADCAST;

        if (!entry->ifa_addr || entry->ifa_addr->sa_family != AF_INET || !entry->ifa_broadaddr ||
            (entry->ifa_flags & (wanted | IFF_LOOPBACK | IFF_POINTOPOINT)) != wanted) {
            continue;
        }
        count = NET_AddBroadcast(list, count, max, ((const struct sockaddr_in *)entry->ifa_addr)->sin_addr.s_addr,
                                 ((const struct sockaddr_in *)entry->ifa_broadaddr)->sin_addr.s_addr);
    }
    freeifaddrs(interfaces);
#endif
    return count;
}
#endif

void Sys_ShowIP(void)
{
    int i;

    for (i = 0; i < numIP; i++) {
        Com_Printf("IP: %i.%i.%i.%i\n", localIP[i][0], localIP[i][1], localIP[i][2], localIP[i][3]);
    }
}

static qboolean NET_GetDvars(void)
{
    qboolean modified;

    modified = 0;
    if (net_noudp && net_noudp->modified) {
        modified = 1;
    }

    net_noudp = Dvar_RegisterBool("net_noudp", 0, 0x1021);

    if (net_noipx && net_noipx->modified) {
        modified = 1;
    }

    net_noipx = Dvar_RegisterBool("net_noipx", 0, 0x1021);

    if (net_socksEnabled && net_socksEnabled->modified) {
        modified = 1;
    }

    net_socksEnabled = Dvar_RegisterBool("net_socksEnabled", 0, 0x1021);

    if (net_socksServer && net_socksServer->modified) {
        modified = 1;
    }

    net_socksServer = Dvar_RegisterString("net_socksServer", "", 0x1021);

    if (net_socksPort && net_socksPort->modified) {
        modified = 1;
    }

    net_socksPort = Dvar_RegisterInt("net_socksPort", 1080, 0, 65535, 0x1021);

    if (net_socksUsername && net_socksUsername->modified) {
        modified = 1;
    }

    net_socksUsername = Dvar_RegisterString("net_socksUsername", "", 0x1021);

    if (net_socksPassword && net_socksPassword->modified) {
        modified = 1;
    }

    net_socksPassword = Dvar_RegisterString("net_socksPassword", "", 0x1021);

    return modified;
}

void NET_Sleep(int msec)
{
#if COD2_WINDOWS_NATIVE
    /* Retail Windows 1.3 NET_Sleep yields even when there is no UDP socket. */
    extern void Win_SleepMs(unsigned int milliseconds);
    Win_SleepMs(msec);
#else
    fd_set fdset;
    struct timeval timeout;

#if COD2_APPLE_SDK
    if (ip_socket < 0) {
#else
    if (!ip_socket) {
#endif
        return;
    }

#if COD2_APPLE_SDK
    FD_ZERO(&fdset);
    FD_SET(ip_socket, &fdset);
#else
    memset(&fdset, 0, 0x80);

#ifdef _WIN32

    fdset.fd_count = 1;
    fdset.fd_array[0] = ip_socket;
#else
    fdset.fds_bits[(unsigned)ip_socket >> 5] |= 1 << (ip_socket & 31);
#endif

#endif
    timeout.tv_sec = msec / 1000;
    timeout.tv_usec = (msec - timeout.tv_sec * 1000) * 1000;

    select(ip_socket + 1, &fdset, NULL, NULL, &timeout);
#endif
}

qboolean Sys_StringToAdr(const char *s, netadr_t *a)
{
    struct sockaddr_in sadr;
    struct hostent *h;

    memset(&sadr, 0, sizeof(sadr));
#if COD2_APPLE_SDK && defined(__APPLE__)
    sadr.sin_len = sizeof(sadr);
#endif
    sadr.sin_family = AF_INET;
    sadr.sin_port = 0;

#if COD2_HOSTED
    /* The local relay resolves the real authorization hostname. */
    if (!I_stricmp(s, "cod2master.activision.com"))
        s = "192.0.2.2";
#endif
    if (I_isdigit((signed char)s[0])) {
        sadr.sin_addr.s_addr = inet_addr(s);
    } else {
        h = gethostbyname(s);
        if (!h) {
            return 0;
        }
#if COD2_APPLE_SDK
        memcpy(&sadr.sin_addr.s_addr, h->h_addr_list[0], sizeof(sadr.sin_addr.s_addr));
#else
        sadr.sin_addr.s_addr = *(unsigned long *)h->h_addr_list[0];
#endif
    }

    if (sadr.sin_family != AF_INET) {
        return 1;
    }

    a->type = NA_IP;
#if COD2_APPLE_SDK
    memcpy(a->ip, &sadr.sin_addr.s_addr, sizeof(a->ip));
#else
    *(unsigned long *)a->ip = sadr.sin_addr.s_addr;
#endif
    a->port = sadr.sin_port;

    return 1;
}

#if COD2_HOSTED
#include "win_net/02.inc"
#endif

qboolean Sys_GetPacket(netadr_t *net_from, msg_t *net_message)
{
#if COD2_HOSTED
#include "win_net/03.inc"
#else
    int protocol;
    int net_socket;
    int ret;
    socklen_t fromlen;
    struct sockaddr from;
    int err;

    for (protocol = 0; protocol <= 1; protocol++) {
        if (protocol == 0) {
            net_socket = ip_socket;
        } else {
            net_socket = ipx_socket;
        }

    #if COD2_APPLE_SDK
    if (net_socket < 0) {
#else
    if (!net_socket) {
#endif
            continue;
        }

#if COD2_CLIENT_AUTOBIND
        /* Winsock cannot receive on a socket that has yet to send or bind. */
        if (net_socket == ip_socket && waitingForSend)
            continue;
#endif
        fromlen = 16;
        ret = recvfrom(net_socket, net_message->data, net_message->maxsize, 0, &from, &fromlen);

        if (ret == -1) {
            err = WSAGetLastError();
            if (err == 10035 || err == 10054) {
                continue;
            }
            Com_Printf("NET_GetPacket: %s\n", strerror(errno));
            continue;
        }

        if (net_socket == ip_socket) {
            memset(from.sa_data + 6, 0, 8);
        }

        if (usingSocks && net_socket == ip_socket) {
            if (memcmp(&from, &socksRelayAddr, fromlen) != 0) {
                goto check_addr;
            }
            if (ret <= 9) {
                continue;
            }
            if (net_message->data[0] != 0 || net_message->data[1] != 0 || net_message->data[2] != 0 || net_message->data[3] != 1) {
                continue;
            }
            net_from->type = NA_IP;
            net_from->ip[0] = net_message->data[4];
            net_from->ip[1] = net_message->data[5];
            net_from->ip[2] = net_message->data[6];
            net_from->ip[3] = net_message->data[7];
            net_from->port = *(unsigned short *)(net_message->data + 8);
            net_message->readcount = 10;
            goto check_size;
        }

    check_addr:
        if (((sockaddr_gen *)&from)->sa_family == AF_INET) {
            sockaddr_gen *from_in = (sockaddr_gen *)&from;
            net_from->type = NA_IP;
#if COD2_APPLE_SDK
            memcpy(net_from->ip, &from_in->sa_addr, sizeof(net_from->ip));
#else
            *(unsigned long *)net_from->ip = from_in->sa_addr;
#endif
            net_from->port = from_in->sa_port;
        }

        net_message->readcount = 0;

    check_size:
        if (ret != net_message->maxsize) {
            net_message->cursize = ret;
            return 1;
        }

        {
            netadr_t tmp;
            tmp = *net_from;
            Com_Printf("Oversize packet from %s\n", NET_AdrToString(tmp));
        }
    }

    return 0;
#endif
}

#if COD2_RECONCILED
Bool Sys_SendPacket(int length, const void *data, netadr_t to)
#else
void Sys_SendPacket(int length, const void *data, netadr_t to)
#endif
{
#if COD2_HOSTED
#include "win_net/04.inc"
#else
    int net_socket;
    struct sockaddr_in addr;
    int ret;
    int err;

    if (to.type != NA_BROADCAST && to.type != NA_IP) {
#if defined(COD2_X64)
        Com_Error(0, "\x15" "Sys_SendPacket: bad address type");
#else
        Com_Error(0, "Sys_SendPacket: bad address type");
#endif
#if defined(COD2_X64)
        return 1;
#else
        return;
#endif
    }

    net_socket = ip_socket;

#if COD2_APPLE_SDK
    if (net_socket < 0) {
#else
    if (!net_socket) {
#endif
#if defined(COD2_X64)
        return 1;
#else
        return;
#endif
    }

    memset(&addr, 0, sizeof(addr));
#if COD2_APPLE_SDK && defined(__APPLE__)
    addr.sin_len = sizeof(addr);
#endif

    if (to.type == NA_BROADCAST) {
        addr.sin_family = AF_INET;
        addr.sin_port = to.port;
        addr.sin_addr.s_addr = 0xFFFFFFFF;
#if COD2_APPLE_SDK
        /* The LAN server list names one network's broadcast address here. */
        if (to.ip[0]) {
            memcpy(&addr.sin_addr.s_addr, to.ip, sizeof(to.ip));
        }
#endif
    } else if (to.type == NA_IP) {
        addr.sin_family = AF_INET;
#if COD2_APPLE_SDK
        memcpy(&addr.sin_addr.s_addr, to.ip, sizeof(to.ip));
#else
        addr.sin_addr.s_addr = *(unsigned long *)to.ip;
#endif
        addr.sin_port = to.port;
    }

    if (usingSocks && to.type == NA_IP) {
        socksBuf[0] = 0;
        socksBuf[1] = 0;
        socksBuf[2] = 0;
        socksBuf[3] = 1;
#if COD2_APPLE_SDK
        memcpy(socksBuf + 4, &addr.sin_addr.s_addr, sizeof(addr.sin_addr.s_addr));
#else
        *(unsigned long *)(socksBuf + 4) = addr.sin_addr.s_addr;
#endif
        *(unsigned short *)(socksBuf + 8) = addr.sin_port;
        memcpy(socksBuf + 10, data, length);
        ret = sendto(net_socket, socksBuf, length + 10, 0, (struct sockaddr *)&socksRelayAddr, 16);
    } else {
        ret = sendto(net_socket, data, length, 0, (struct sockaddr *)&addr, 16);
    }

    if (ret != -1) {
#if COD2_CLIENT_AUTOBIND
        waitingForSend = 0;
#endif
#if defined(COD2_X64)
        return 1;
#else
        return;
#endif
    }

    err = WSAGetLastError();
    if (err == 10035) {
#if defined(COD2_X64)
        return 1;
#else
        return;
#endif
    }

#if COD2_APPLE_SDK
    /* A network that has just gone away must not fill the console. */
    if (to.type == NA_BROADCAST && to.ip[0]) {
        return 1;
    }
#endif

    if (err == 10049) {
        if (to.type == NA_BROADCAST) {
#if defined(COD2_X64)
            return 1;
#else
            return;
#endif
        }
    }

    Com_Printf("Sys_SendPacket: %s\n", strerror(errno));
#if defined(COD2_X64)
    return 0;
#endif
#endif
}

void NET_OpenIP(void)
{
    const dvar_t *ip;
    const dvar_t *port;
    int i;
    SOCKET newsocket;
    int _true;
    int sock_i;
    const char *s;
    int err;

    ip = Dvar_RegisterString("net_ip", "localhost", 0x1020);
    port = Dvar_RegisterInt("net_port", 28960, 0, 65535, 0x1020);
#if COD2_CLIENT_AUTOBIND
    /* A chosen interface, port or proxy must still be honoured, especially
     * an explicitly loopback-only run. Never widen its bind. */
    automaticPort = !net_socksEnabled->current.enabled && port->current.integer == 28960 &&
                    ip->current.string && !I_stricmp(ip->current.string, "localhost");
    waitingForSend = 0;
#endif

    for (i = 0; i < 10; i++) {
        int boundPort;
        boundPort = i + port->current.integer;
        s = ip->current.string;

        _true = 1;
        sock_i = 1;

#if COD2_CLIENT_AUTOBIND
        if (!hosting && automaticPort)
            Com_Printf("Opening an outbound UDP socket\n");
        else
#endif
        if (!s) {
            Com_Printf("Opening IP socket: localhost:%i\n", boundPort);
        } else {
            Com_Printf("Opening IP socket: %s:%i\n", s, boundPort);
        }

        newsocket = socket(2, 2, 17);
        if (newsocket == -1) {
            err = WSAGetLastError();
            if (err != 10047) {
                Com_Printf("WARNING: UDP_OpenSocket: socket: %s\n", strerror(errno));
#if COD2_APPLE_SDK
                ip_socket = -1;
#else
                ip_socket = 0;
#endif
                goto next_check;
            }
#if COD2_APPLE_SDK
            ip_socket = -1;
#else
            ip_socket = 0;
#endif
            goto next_check;
        }

        if (ioctlsocket(newsocket, 0x8004667e, (unsigned long *)&_true) == -1) {
            Com_Printf("WARNING: UDP_OpenSocket: ioctl FIONBIO: %s\n", strerror(errno));
#if COD2_APPLE_SDK
            closesocket(newsocket);
#endif
#if COD2_APPLE_SDK
            ip_socket = -1;
#else
            ip_socket = 0;
#endif
            goto next_check;
        }

        if (setsockopt(newsocket, SOL_SOCKET, SO_BROADCAST, (const char *)&sock_i, sizeof(sock_i)) == -1) {
            Com_Printf("WARNING: UDP_OpenSocket: setsockopt SO_BROADCAST: %s\n", strerror(errno));
            closesocket(newsocket);
#if COD2_APPLE_SDK
            ip_socket = -1;
#else
            ip_socket = 0;
#endif
            goto next_check;
        }

#if COD2_WINDOWS_NATIVE
        /* A wildcard client bind can otherwise share the same port with an
         * address-specific host in this account. Its replies can land on the
         * host socket. Reject overlap and let the client try the next port. */
        if (setsockopt(newsocket, SOL_SOCKET, SO_EXCLUSIVEADDRUSE, (const char *)&sock_i, sizeof(sock_i)) == SOCKET_ERROR) {
            Com_Printf("WARNING: UDP_OpenSocket: SO_EXCLUSIVEADDRUSE: %i\n", WSAGetLastError());
            closesocket(newsocket);
            ip_socket = 0;
            goto next_check;
        }
#endif

#if COD2_CLIENT_AUTOBIND
        if (!hosting && automaticPort) {
            ip_socket = newsocket;
            waitingForSend = 1;
            goto do_local_address;
        }
#endif
        {
            struct sockaddr_in address;

            memset(&address, 0, sizeof(address));
#if COD2_APPLE_SDK && defined(__APPLE__)
            address.sin_len = sizeof(address);
#endif

            if (s && s[0] && I_stricmp(s, "localhost") != 0) {

                address.sin_family = AF_INET;
                address.sin_port = 0;
                if (I_isdigit((signed char)s[0])) {
                    address.sin_addr.s_addr = inet_addr(s);
                } else {
                    struct hostent *h = gethostbyname(s);
                    if (h) {
#if COD2_APPLE_SDK
                        memcpy(&address.sin_addr.s_addr, h->h_addr_list[0], sizeof(address.sin_addr.s_addr));
#else
                        address.sin_addr.s_addr = *(unsigned long *)h->h_addr_list[0];
#endif
                    }
                }
            } else {
                address.sin_addr.s_addr = 0;
            }

            if (boundPort == -1) {
                address.sin_port = 0;
            } else {
                address.sin_port = htons(boundPort);
            }
            address.sin_family = AF_INET;

            if (bind(newsocket, (struct sockaddr *)&address, 16) == -1) {
                Com_Printf("WARNING: UDP_OpenSocket: bind: %s\n", strerror(errno));
                closesocket(newsocket);
#if COD2_APPLE_SDK
                ip_socket = -1;
#else
                ip_socket = 0;
#endif
                goto next_check;
            }

            ip_socket = newsocket;
        }

    next_check:
#if COD2_APPLE_SDK
        if (ip_socket >= 0) {
#else
        if (ip_socket) {
#endif
            Dvar_SetInt(port, i + port->current.integer);

            if (net_socksEnabled->current.enabled) {

                int sockPort;
                sockPort = i + port->current.integer;

                usingSocks = 0;
                Com_Printf("Opening connection to SOCKS server.\n");

                socks_socket = socket(2, 1, 6);
                if (socks_socket == -1) {
                    WSAGetLastError();
                    Com_Printf("WARNING: NET_OpenSocks: socket: %s\n", strerror(errno));
                    goto do_local_address;
                }

                {
                    struct hostent *hp;
                    hp = gethostbyname(net_socksServer->current.string);
                    if (!hp) {
                        WSAGetLastError();
                        Com_Printf("WARNING: NET_OpenSocks: gethostbyname: %s\n", strerror(errno));
                        goto do_local_address;
                    }
                    if (hp->h_addrtype != AF_INET) {
#if defined(COD2_X64)
                        Com_Printf("WARNING: NET_OpenSocks: gethostbyname: address type was not AF_INET\n");
#else
                        Com_Printf("WARNING: NET_OpenSocks: address type not AF_INET.\n");
#endif
                        goto do_local_address;
                    }

                    {
                        struct sockaddr_in saddr;
                        char buf[64];
                        int rlen;
                        int useAuth;

                        memset(&saddr, 0, sizeof(saddr));
#if COD2_APPLE_SDK && defined(__APPLE__)
                        saddr.sin_len = sizeof(saddr);
#endif
                        saddr.sin_family = AF_INET;
#if COD2_APPLE_SDK
                        memcpy(&saddr.sin_addr.s_addr, hp->h_addr_list[0], sizeof(saddr.sin_addr.s_addr));
#else
                        saddr.sin_addr.s_addr = *(unsigned long *)((struct hostent *)hp)->h_addr_list[0];
#endif
                        saddr.sin_port = htons(net_socksPort->current.integer);

                        if (connect(socks_socket, (struct sockaddr *)&saddr, 16) == -1) {
                            WSAGetLastError();
                            Com_Printf("NET_OpenSocks: connect: %s\n", strerror(errno));
                            goto do_local_address;
                        }

                        if (net_socksUsername->current.string[0] || net_socksPassword->current.string[0]) {
                            useAuth = 1;
                        } else {
                            useAuth = 0;
                        }

                        buf[0] = 5;
                        if (useAuth) {
                            buf[1] = 2;
                            buf[2] = (-useAuth) & 2;
#if defined(COD2_X64)
                            rlen = send(socks_socket, buf, 4, 0);
#else
                            send(socks_socket, buf, 4, 0);
#endif
                        } else {
                            buf[1] = 1;
                            buf[2] = (-useAuth) & 2;
#if defined(COD2_X64)
                            rlen = send(socks_socket, buf, 3, 0);
#else
                            send(socks_socket, buf, 3, 0);
#endif
                        }

#if defined(COD2_X64)
                        if (rlen == -1) {
                            WSAGetLastError();
                            Com_Printf("NET_OpenSocks: send: %s\n", strerror(errno));
                            goto do_local_address;
                        }
#else
                        if (send(socks_socket, buf, 0, 0) == -1) {

                        }
#endif

                        rlen = recv(socks_socket, buf, 64, 0);
                        if (rlen == -1) {
                            WSAGetLastError();
                            Com_Printf("NET_OpenSocks: recv: %s\n", strerror(errno));
                            goto do_local_address;
                        }
                        if (rlen != 2 || buf[0] != 5) {
                            Com_Printf("NET_OpenSocks: bad response\n");
                            goto do_local_address;
                        }

                        if (buf[1] == 0) {

                        } else if (buf[1] == 2) {

                            int ulen, plen;
                            ulen = strlen(net_socksUsername->current.string);
                            plen = strlen(net_socksPassword->current.string);

                            buf[0] = 1;
                            buf[1] = (char)ulen;
                            if (ulen) {
                                memcpy(buf + 2, net_socksUsername->current.string, ulen);
                            }
                            buf[2 + ulen] = (char)plen;
                            if (plen) {
                                memcpy(buf + 2 + ulen + 1, net_socksPassword->current.string, plen);
                            }
                            if (send(socks_socket, buf, 3 + ulen + plen, 0) == -1) {
                                WSAGetLastError();
                                Com_Printf("NET_OpenSocks: send: %s\n", strerror(errno));
                                goto do_local_address;
                            }
                            rlen = recv(socks_socket, buf, 64, 0);
                            if (rlen == -1) {
                                WSAGetLastError();
                                Com_Printf("NET_OpenSocks: recv: %s\n", strerror(errno));
                                goto do_local_address;
                            }
                            if (rlen != 2 || buf[0] != 1) {
                                Com_Printf("NET_OpenSocks: bad response\n");
                                goto do_local_address;
                            }
                            if (buf[1] != 0) {
                                Com_Printf("NET_OpenSocks: authentication failed\n");
                                goto do_local_address;
                            }
                        } else {
                            Com_Printf("NET_OpenSocks: request denied\n");
                            goto do_local_address;
                        }

                        buf[0] = 5;
                        buf[1] = 3;
                        buf[2] = 0;
                        buf[3] = 1;
#if COD2_APPLE_SDK
                        memset(buf + 4, 0, 4);
#else
                        *(unsigned long *)(buf + 4) = 0;
#endif
                        {
                            unsigned short sp = (unsigned short)((sockPort >> 8) | (sockPort << 8));
                            *(unsigned short *)(buf + 8) = sp;
                        }
                        if (send(socks_socket, buf, 10, 0) == -1) {
                            WSAGetLastError();
                            Com_Printf("NET_OpenSocks: send: %s\n", strerror(errno));

                        }

                        rlen = recv(socks_socket, buf, 64, 0);
                        if (rlen == -1) {
                            WSAGetLastError();
                            Com_Printf("NET_OpenSocks: recv: %s\n", strerror(errno));
                            goto do_local_address;
                        }
                        if (rlen <= 1 || buf[0] != 5) {
                            Com_Printf("NET_OpenSocks: bad response\n");
                            goto do_local_address;
                        }

                        if (buf[1] != 0) {
                            Com_Printf("NET_OpenSocks: request denied: %i\n", (unsigned char)buf[1]);
                            goto do_local_address;
                        }

                        if (buf[3] != 1) {
                            Com_Printf("NET_OpenSocks: relay address is not IPV4: %i\n", (unsigned char)buf[3]);
                            goto do_local_address;
                        }

#if COD2_APPLE_SDK
                        if (rlen < 10) {
                            Com_Printf("NET_OpenSocks: truncated relay response\n");
                            goto do_local_address;
                        }
                        {
                            struct sockaddr_in relay;
                            memset(&relay, 0, sizeof(relay));
#if COD2_APPLE_SDK && defined(__APPLE__)
                            relay.sin_len = sizeof(relay);
#endif
                            relay.sin_family = AF_INET;
                            memcpy(&relay.sin_addr.s_addr, buf + 4, 4);
                            memcpy(&relay.sin_port, buf + 8, 2);
                            memcpy(&socksRelayAddr, &relay, sizeof(relay));
                        }
#else
                        ((byte *)&socksRelayAddr)[1] = 2;
                        *(unsigned long *)(((byte *)&socksRelayAddr) + 4) = *(unsigned long *)(buf + 4);
                        *(unsigned short *)(((byte *)&socksRelayAddr) + 2) = *(unsigned short *)(buf + 8);
                        memset(((byte *)&socksRelayAddr) + 8, 0, 8);
#endif

                        usingSocks = 1;
                    }
                }
            }

        do_local_address:
#if COD2_APPLE_SDK
            if (!usingSocks && socks_socket >= 0) {
                closesocket(socks_socket);
                socks_socket = -1;
            }
#endif

#if COD2_WINDOWS_NATIVE
            {
                char hostname[256];
                struct hostent *host;
                int i;
                uint32_t bindAddress = s ? inet_addr(s) : INADDR_NONE;
                /* A loopback-only socket needs no machine-name lookup. */
                if ((ntohl(bindAddress) >> 24) == 127) {
                    memcpy(localIP[0], &bindAddress, sizeof(localIP[0]));
                    numIP = 1;
                    return;
                }
                numIP = 0;
                if (gethostname(hostname, sizeof(hostname)) == -1) {
                    Com_Printf("NET_GetLocalAddress: gethostname: %s\n", strerror(errno));
                    return;
                }
                host = gethostbyname(hostname);
                if (!host) {
                    Com_Printf("NET_GetLocalAddress: gethostbyname: %s\n", strerror(errno));
                    return;
                }
                Com_Printf("Hostname: %s\n", host->h_name);
                for (i = 0; host->h_addr_list[i] && numIP < 16; i++, numIP++) {
                    memcpy(localIP[numIP], host->h_addr_list[i], sizeof(localIP[numIP]));
                    Com_Printf("IP: %i.%i.%i.%i\n", localIP[numIP][0], localIP[numIP][1],
                               localIP[numIP][2], localIP[numIP][3]);
                }
            }
#elif COD2_APPLE_SDK
            {
                struct ifaddrs *interfaces, *entry;
                numIP = 0;
                if (getifaddrs(&interfaces) != 0) {
                    Com_Printf("NET_GetLocalAddress: getifaddrs: %s\n", strerror(errno));
                    return;
                }
                for (entry = interfaces; entry && numIP < 16; entry = entry->ifa_next) {
                    const struct sockaddr_in *address;
                    if (!entry->ifa_addr || entry->ifa_addr->sa_family != AF_INET || !(entry->ifa_flags & IFF_UP))
                        continue;
                    address = (const struct sockaddr_in *)entry->ifa_addr;
                    memcpy(localIP[numIP], &address->sin_addr.s_addr, sizeof(localIP[numIP]));
                    Com_Printf("IP: %i.%i.%i.%i (%s)\n", localIP[numIP][0], localIP[numIP][1],
                               localIP[numIP][2], localIP[numIP][3], entry->ifa_name);
                    numIP++;
                }
                freeifaddrs(interfaces);
            }
#else
            {
                char hostname[512];
#if COD2_APPLE_SDK
                struct ifconf ifconf;
#else
                struct {
                    int ifc_len;
                    char *ifc_buf;
                } ifconf;
#endif
                int tmpSocket;

                numIP = 0;
                ifconf.ifc_len = 512;
                ifconf.ifc_buf = hostname;

                tmpSocket = socket(2, 2, 0);
                if (tmpSocket < 0) {
                    Com_Printf("NET_GetLocalAddress: Unable to create temporary socket, errno = %i\n", errno);
                    return;
                }

                if (ioctl(tmpSocket, 0xc0086924, &ifconf) != 0) {
                    Com_Printf("NET_GetLocalAddress: Unable to get list of network interfaces, errno = %i\n", errno);
                    return;
                }

                {
                    char *ifr = ifconf.ifc_buf;
                    char *ifr_end = ifconf.ifc_buf + ifconf.ifc_len;

                    while (ifr < ifr_end) {
                        char *next_ent;
                        int sa_len;

                        if (ifr[17] != 0x12) {
                            sa_len = ((unsigned char)ifr[16]) - 16;
                            if (sa_len < 0)
                                sa_len = 0;
                            ifr = ifr + 32 + sa_len;
                            continue;
                        }

                        {
                            char *ifr2 = ifconf.ifc_buf;
                            while (ifr2 < ifr_end) {
                                if (ifr2[17] != 2) {
                                    sa_len = ((unsigned char)ifr2[16]) - 16;
                                    if (sa_len < 0)
                                        sa_len = 0;
                                    ifr2 = ifr2 + 32 + sa_len;
                                    continue;
                                }
                                if (strncmp(ifr2, ifr, 16) != 0) {
                                    sa_len = ((unsigned char)ifr2[16]) - 16;
                                    if (sa_len < 0)
                                        sa_len = 0;
                                    ifr2 = ifr2 + 32 + sa_len;
                                    continue;
                                }

                                {
                                    char *p = ifr;
                                    int remaining = 16;
                                    while (*p && remaining) {
                                        p++;
                                        remaining--;
                                    }
                                }

                                if (ifr[20] == 0x18) {
                                    sa_len = ((unsigned char)ifr2[16]) - 16;
                                    if (sa_len < 0)
                                        sa_len = 0;
                                    ifr2 = ifr2 + 32 + sa_len;
                                    continue;
                                }

                                {
                                    char namebuf[16];
                                    unsigned long ipaddr;

                                    strncpy(namebuf, ifr2, 16);
                                    if (ioctl(tmpSocket, 0xc020690d, namebuf) < 0) {
                                        Com_Printf("NET_GetLocalAddress: Unable to get local address for interface %s, errno = %i\n", ifr2, errno);
                                        sa_len = ((unsigned char)ifr2[16]) - 16;
                                        if (sa_len < 0)
                                            sa_len = 0;
                                        ifr2 = ifr2 + 32 + sa_len;
                                        continue;
                                    }

                                    ipaddr = cod2_bswap32(*(unsigned long *)(namebuf + 20));
                                    localIP[numIP][0] = (ipaddr >> 24) & 0xFF;
                                    localIP[numIP][1] = (ipaddr >> 16) & 0xFF;
                                    localIP[numIP][2] = (ipaddr >> 8) & 0xFF;
                                    localIP[numIP][3] = ipaddr & 0xFF;
                                    Com_Printf("IP: %i.%i.%i.%i (%s)\n",
                                               localIP[numIP][0], localIP[numIP][1],
                                               localIP[numIP][2], localIP[numIP][3], ifr2);
                                    numIP++;
                                }

                                sa_len = ((unsigned char)ifr2[16]) - 16;
                                if (sa_len < 0)
                                    sa_len = 0;
                                ifr2 = ifr2 + 32 + sa_len;
                            }
                        }

                        sa_len = ((unsigned char)ifr[16]) - 16;
                        if (sa_len < 0)
                            sa_len = 0;
                        ifr = ifr + 32 + sa_len;
                    }

                    close(tmpSocket);
                }
            }
#endif
            return;
        }
    }

    Com_Printf("WARNING: Couldn't allocate IP port\n");
}

void NET_Config(qboolean enableNetworking)
{
    qboolean modified;
    qboolean stop;
    qboolean start;

    modified = NET_GetDvars();

    if (net_noudp->current.enabled && net_noipx->current.enabled) {
        enableNetworking = 0;
    }

    if (enableNetworking == networkingEnabled) {
        if (!modified || !enableNetworking) {
            return;
        }
        start = 1;
        goto close_sockets;
    }

    if (enableNetworking) {
        stop = 0;
        start = 1;
    } else {
        stop = 1;
        start = 0;
    }

    networkingEnabled = enableNetworking;

    if (!stop) {
        goto check_start;
    }

close_sockets:
#if COD2_APPLE_SDK
    if (ip_socket >= 0) {
#else
    if (ip_socket && ip_socket != (SOCKET)-1) {
#endif
        closesocket(ip_socket);
#if COD2_APPLE_SDK
        ip_socket = -1;
#else
        ip_socket = 0;
#endif
    }

#if COD2_APPLE_SDK
    if (socks_socket >= 0) {
#else
    if (socks_socket && socks_socket != (SOCKET)-1) {
#endif
        closesocket(socks_socket);
#if COD2_APPLE_SDK
        socks_socket = -1;
#else
        socks_socket = 0;
#endif
    }

check_start:
#if COD2_APPLE_SDK
    if (start || stop)
        usingSocks = 0;
#endif
    if (!start) {
        return;
    }

    if (!net_noudp->current.enabled) {
#if !COD2_HOSTED
        NET_OpenIP();
#endif
    }
}

#if COD2_CLIENT_AUTOBIND
/* Switch once per listen-server lifetime, never during a map rotation.
 * A dedicated server opens its ordinary socket at startup. */
void NET_SetHosting(qboolean active)
{
    if (hosting == active)
        return;
    hosting = active;
    if (!networkingEnabled || !automaticPort)
        return;
    NET_Config(0);
    if (!active)
        Dvar_SetInt(Dvar_RegisterInt("net_port", 28960, 0, 65535, 0x1020), 28960);
    NET_Config(1);
}
#endif

void NET_Init(void)
{
    int r;

    r = WSAStartup(0x101, &winsockdata);
    if (r) {
        Com_Printf("WARNING: Network initialization failed, returned %d\n", r);
        return;
    }

    winsockInitialized = 1;
    Com_Printf("Network Initialized\n");
    NET_GetDvars();
    NET_Config(1);
}

void NET_Restart(void)
{
    NET_Config(networkingEnabled);
}
