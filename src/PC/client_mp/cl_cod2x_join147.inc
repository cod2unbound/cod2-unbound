/* The saved server list has a fixed layout. Extra details belong to an
   address, not a row number (sorting and refresh move the rows). */
#include "cl_cod2x_join147.h"
typedef struct {
    netadr_t address;
    char name[256];
    unsigned seen, sent;
    int attempts, clients, players, bots;
} JoinDetail;

enum { JOIN_SLOTS = 4096 };
static JoinDetail details[JOIN_SLOTS];
static int joinActive, populationChanged;

static JoinDetail *JoinFind(netadr_t address, int insert)
{
    if (!address.port)
        return NULL;
    unsigned h = address.port;
    for (int i = 0; i < 4; ++i)
        h = h*33 + address.ip[i];
    JoinDetail *oldest = NULL;
    for (int i = 0; i < 8; ++i) {
        JoinDetail *d = details + ((h+i) % JOIN_SLOTS);
        if (d->address.port && NET_CompareAdr(address, d->address))
            return d;
        if (!oldest || !d->address.port || (int)(d->seen-oldest->seen) < 0)
            oldest = d;
    }
    if (!insert)
        return NULL;
    memset(oldest, 0, sizeof(*oldest));
    oldest->address = address;
    oldest->players = -1;
    return oldest;
}

static void JoinRemember(const serverInfo_t *server, const char *name)
{
    JoinDetail *d = JoinFind(server->adr, 1);
    if (!d)
        return;
    unsigned now = Sys_Milliseconds();
    if (d->clients != server->clients || now-d->seen > 5000) {
        d->players = -1;
        d->attempts = d->bots = 0;
    }
    d->seen = now;
    d->clients = server->clients;
    if (!d->clients)
        d->players = d->bots = 0;
    int n = Cod2x_WholeBytes(name, sizeof(d->name)-1);
    memcpy(d->name, name, n);
    d->name[n] = 0;
}

const char *CL_BrowserName(const serverInfo_t *server)
{
    JoinDetail *d = JoinFind(server->adr, 0);
    return d && d->name[0] ? d->name : server->hostName;
}

int CL_BrowserCounts(const serverInfo_t *server, int *bots)
{
    JoinDetail *d = JoinFind(server->adr, 0);
    *bots = d && d->players >= 0 ? d->bots : 0;
    return d && d->players >= 0 ? d->players : (unsigned char)server->clients;
}

/* Ask only for a server that answered our ping during Join. Bound both
   the number of outstanding sends per frame and the retries per address. */
int CL_BrowserFrame(int active)
{
    static unsigned cursor, lastSend;
    unsigned now = Sys_Milliseconds();
    joinActive = active;
    if (!active)
        return 0;
    if (now-lastSend >= 25) {
        for (int i = 0; i < JOIN_SLOTS; ++i) {
            JoinDetail *d = details+(cursor++ % JOIN_SLOTS);
            if (!d->address.port || !d->clients || d->players >= 0 || now-d->seen > 30000 ||
                d->attempts >= 3 || (d->attempts && now-d->sent < 1500))
                continue;
            d->attempts++;
            d->sent = lastSend = now;
            NET_OutOfBandPrint(NS_CLIENT1, d->address, "getstatus");
            break;
        }
    }
    int changed = populationChanged;
    populationChanged = 0;
    return changed;
}

/* Inspect a bounded copy of each row. The same response may also be
   needed by the status popup, so leave the message cursor untouched. */
static void JoinStatus(netadr_t address, const msg_t *msg)
{
    JoinDetail *d = JoinFind(address, 0);
    if (!joinActive || !d || !d->attempts || (unsigned)Sys_Milliseconds()-d->sent > 3000 ||
        msg->overflowed || !msg->data || msg->readcount < 0 || msg->readcount >= msg->cursize ||
        msg->cursize > msg->maxsize)
        return;
    const char *p = (const char *)msg->data+msg->readcount;
    const char *end = (const char *)msg->data+msg->cursize;
    const char *header = memchr(p, '\n', end-p);
    if (!header || p[0] != '\\')
        return;
    int players = 0, bots = 0;
    for (p = header+1; p < end && *p; ) {
        const char *next = memchr(p, '\n', end-p);
        if (!next)
            next = end;
        char line[512];
        if (next-p >= (int)sizeof(line))
            return;
        memcpy(line, p, next-p);
        line[next-p] = 0;
        char *scoreEnd, *pingEnd;
        strtol(line, &scoreEnd, 10);
        long ping = strtol(scoreEnd, &pingEnd, 10);
        if (scoreEnd != line && pingEnd != scoreEnd) {
            pingEnd += strspn(pingEnd, " \t");
            if (*pingEnd == '"') {
                if (ping <= 0 || ping >= 999 || !I_strnicmp(pingEnd+1, "bot", 3))
                    ++bots;
                else
                    ++players;
            }
        }
        if (players+bots > 256)
            return;
        if (next == end)
            break;
        p = next+1;
    }
    d->players = players;
    d->bots = bots;
    d->attempts = 0;
    populationChanged = 1;
}
