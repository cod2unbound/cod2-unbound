/* A copy per recipient. In particular there is no shared pending table:
   two spectators can see different values for the same player. */
#include "PC/qcommon/cod2x_data147.h"
#include <stdlib.h>
typedef struct {
    char *queued, *sent;
    unsigned version;
    int lost;
} ServerDataValue;

typedef struct {
    ServerDataValue value[COD2X_DATA_COUNT];
    char *wire;
    unsigned version, base;
    int channel, part, parts, last;
} ServerDataPeer;

static ServerDataPeer dataPeer[COD2X_SCRIPT_CLIENTS];
static unsigned dataVersion;

static void SV_ClearData(int slot)
{
    ServerDataPeer *p = dataPeer+slot;
    /* A fast restart drops our baseline. The client can still display it until
       the next complete value, including an explicit empty one. */
    unsigned lost = 0;
    for (int i = 0; i < COD2X_DATA_COUNT; ++i) {
        if (p->value[i].lost || p->value[i].version)
            lost |= 1u << i;
        free(p->value[i].queued);
        free(p->value[i].sent);
    }
    free(p->wire);
    memset(p, 0, sizeof(*p));
    for (int i = 0; i < COD2X_DATA_COUNT; ++i)
        p->value[i].lost = (lost >> i) & 1;
}

void SV_Cod2xNewGamestate(int slot)
{
    if ((unsigned)slot >= COD2X_SCRIPT_CLIENTS)
        return;
    SV_ClearData(slot);
    memset(dataPeer[slot].value, 0, sizeof(dataPeer[slot].value));
}

int SV_Cod2xPublish(int slot, int channel, const char *text)
{
    if ((unsigned)slot >= COD2X_SCRIPT_CLIENTS || (unsigned)channel >= COD2X_DATA_COUNT || !text)
        return 0;
    ServerDataValue *v = dataPeer[slot].value+channel;
    if (!v->lost && !strcmp(v->sent ? v->sent : "", text)) {
        free(v->queued);
        v->queued = NULL;
        return 1;
    }
    if (v->queued && !strcmp(v->queued, text))
        return 1;
    size_t length = strlen(text);
    if (length > COD2X_DATA_LIMIT || strpbrk(text, " \t\r\n\"%$"))
        return 0;
    char *copy = malloc(length+1);
    if (!copy)
        return 0;
    memcpy(copy, text, length+1);
    free(v->queued);
    v->queued = copy;
    return 1;
}

static int SV_DataNumber(char *out, unsigned n)
{
    static const char alphabet[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_";
    int count = 0;
    do {
        unsigned digit = n & 31;
        n >>= 5;
        out[count++] = alphabet[digit + (n ? 32 : 0)];
    } while (n);
    return count;
}

/* A changed score or ping often leaves two long unchanged spans. Encode
   either as a copy from the previous complete value. Literal transmission
   remains available for a new client or a wholly different definition. */
static char *SV_DataDelta(const char *old, const char *next, unsigned *base)
{
    int n = (int)strlen(next);
    char *out = malloc((size_t)n+24);
    if (!out)
        return NULL;
    int prior = old ? (int)strlen(old) : 0;
    int common = n < prior ? n : prior, prefix = 0, suffix = 0, pos = 0;
    while (prefix < common && old[prefix] == next[prefix])
        ++prefix;
    while (suffix < common-prefix && old[prior-1-suffix] == next[n-1-suffix])
        ++suffix;
    if (prefix < 5)
        prefix = 0;
    if (suffix < 8)
        suffix = 0;
    if (prefix) {
        out[pos++] = '$';
        out[pos++] = 'A';
        pos += SV_DataNumber(out+pos, prefix);
    }
    memcpy(out+pos, next+prefix, n-prefix-suffix);
    pos += n-prefix-suffix;
    if (suffix) {
        int offset = prior-n;
        out[pos++] = '$';
        pos += SV_DataNumber(out+pos, offset < 0 ? -offset*2-1 : offset*2);
        pos += SV_DataNumber(out+pos, suffix);
    }
    if (pos >= n || !*base) {
        *base = 0;
        memcpy(out, next, n+1);
    } else
        out[pos] = 0;
    return out;
}

static int SV_DataBegin(ServerDataPeer *p)
{
    static const byte order[] = {6,7,0,1,2,3,4,5,8,9,10,11,12,13,14,15,16,17,18};
    for (int j = 0; j < COD2X_DATA_COUNT; ++j) {
        int i = order[j];
        ServerDataValue *v = p->value+i;
        if (!v->queued)
            continue;
        if (++dataVersion > 0x7fffffff)
            dataVersion = 1;
        p->base = dataVersion > v->version ? v->version : 0;
        p->wire = SV_DataDelta(v->sent, v->queued, &p->base);
        if (!p->wire)
            return 0;
        free(v->sent);
        v->sent = v->queued;
        v->queued = NULL;
        v->lost = 0;
        v->version = p->version = dataVersion;
        p->channel = i;
        p->part = 0;
        p->parts = ((int)strlen(p->wire)+COD2X_DATA_PART-1)/COD2X_DATA_PART;
        if (!p->parts)
            p->parts = 1;
        return 1;
    }
    return 0;
}

static void SV_DataFlush(int slot, client_t *recipient)
{
    ServerDataPeer *p = dataPeer+slot;
    if (recipient->reliableAcknowledge < p->last ||
        (unsigned)recipient->reliableSequence-(unsigned)recipient->reliableAcknowledge > 64)
        return;
    for (int i = 0; i < 4; ++i) {
        if (!p->wire && !SV_DataBegin(p))
            break;
        SV_SendServerCommand(recipient, SV_CMD_RELIABLE, "S %d %u %u %d %d %.*s", p->channel,
                             p->base, p->version, p->part, p->parts, COD2X_DATA_PART,
                             p->wire+p->part*COD2X_DATA_PART);
        p->last = recipient->reliableSequence;
        if (++p->part == p->parts) {
            free(p->wire);
            p->wire = NULL;
        }
    }
}
