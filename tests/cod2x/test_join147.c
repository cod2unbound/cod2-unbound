/* Exercise browser refresh and status handling without a socket. */
#include "common_types.h"
#include <assert.h>
#include <stdlib.h>
#include <strings.h>
#include <stdio.h>
#include <string.h>

static int now, requests;
static int Sys_Milliseconds(void) { return now; }
static int NET_CompareAdr(netadr_t a, netadr_t b)
{
    return a.port == b.port && a.type == b.type && !memcmp(a.ip, b.ip, 4);
}
static int NET_OutOfBandPrint(netsrc_t source, netadr_t to, const char *request)
{
    assert(source == NS_CLIENT1 && to.ip[0] == 127 && to.port == 123 && !strcmp(request, "getstatus"));
    ++requests;
    return 1;
}
#define I_strnicmp strncasecmp
#include "PC/client_mp/cl_cod2x_join147.inc"

int main(void)
{
    serverInfo_t server = {0};
    server.adr.ip[0] = 127;
    server.adr.ip[3] = 1;
    server.adr.port = 123;
    server.clients = 4;
    strcpy(server.hostName, "Cached server");
    const char *name = "^2Long $3name @5with colour codes: ^7Αθήνα Étoile";
    assert(!strcmp(CL_BrowserName(&server), "Cached server"));
    now = 100;
    JoinRemember(&server, name);
    assert(!strcmp(CL_BrowserName(&server), name));
    assert(JoinMatches(name, "long NAME with"));
    assert(JoinMatches(name, "αθήνα étoile"));
    assert(JoinMatches("mp_Farmhouse", "FARM") && !JoinMatches("mp_dawn", "town"));
    int bots = -1;
    assert(CL_BrowserCounts(&server, &bots) == 4 && !bots);
    assert(!CL_BrowserFrame(0) && !requests);
    assert(!CL_BrowserFrame(1) && requests == 1);
    now += 1499;
    CL_BrowserFrame(1);
    assert(requests == 1);
    ++now;
    CL_BrowserFrame(1);
    assert(requests == 2);
    char packet[] = "skip\\key\\value\n2 30 \"A\"\n-1 0 \"B\"\n1 999 \"C\"\n2 30 \"BOT4\"\n";
    msg_t message = {0};
    message.data = (byte *)packet;
    message.readcount = 4;
    message.cursize = message.maxsize = sizeof(packet)-1;
    netadr_t other = server.adr;
    other.port++;
    JoinStatus(other, &message);
    assert(CL_BrowserCounts(&server, &bots) == 4 && !bots);
    message.overflowed = 1;
    JoinStatus(server.adr, &message);
    assert(CL_BrowserCounts(&server, &bots) == 4 && !bots);
    message.overflowed = 0;
    JoinStatus(server.adr, &message);
    assert(message.readcount == 4 && CL_BrowserCounts(&server, &bots) == 1 && bots == 3);
    assert(CL_BrowserFrame(1) && !CL_BrowserFrame(1));
    now += 5100;
    JoinRemember(&server, name);
    CL_BrowserFrame(1);
    assert(requests == 3);
    message.cursize = (int)(strchr(packet, '\n') - packet)+1;
    JoinStatus(server.adr, &message);
    assert(!CL_BrowserCounts(&server, &bots) && !bots);
    puts("PASS Join search, full names, counts, old addresses and bounded status requests");
    return 0;
}
