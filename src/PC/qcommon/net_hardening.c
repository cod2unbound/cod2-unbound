/* Checks on input that arrives from the network: download names and
 * addresses, reliable-command acknowledgements, passwords, and the query rate
 * limit. The original game has none of them; every build applies them. */
#include "common_types.h"
#include "PC/qcommon/net_hardening.h"
#include <string.h>
#ifdef _WIN32
extern __declspec(dllimport) int __cdecl rand_s(unsigned int *value);
#else
#include <stdio.h>
#endif

static int NetHardening_Lower(int c)
{
    return c >= 'A' && c <= 'Z' ? c - 'A' + 'a' : c;
}

static int NetHardening_EndsWith(const char *name, size_t len, const char *suffix)
{
    size_t n = strlen(suffix);
    size_t i;

    if (len < n)
        return 0;
    for (i = 0; i < n; ++i) {
        if (NetHardening_Lower((unsigned char)name[len - n + i]) != suffix[i])
            return 0;
    }
    return 1;
}

int NetHardening_ValidDownloadName(const char *name, int require_iwd_ext)
{
    const char *p;
    const char *part;
    size_t len;

    if (!name || name[0] == '\0')
        return 0;

    /* An absolute path, a Windows share, or a drive or stream (":"). */
    if (name[0] == '/' || name[0] == '\\')
        return 0;

    for (p = name; *p; ++p) {
        if (*p == ':' || (unsigned char)*p < 0x20 || (unsigned char)*p == 0x7f)
            return 0;
    }

    /* No folder part made only of dots: "." and ".." leave the game folder,
     * and Windows treats "..." and longer like ".". Dots inside a name such
     * as "zzz_map_v1.2.iwd" are fine. */
    part = name;
    for (p = name;; ++p) {
        if (*p == '\0' || *p == '/' || *p == '\\') {
            const char *q;
            int dotsOnly = p > part;

            for (q = part; q < p; ++q) {
                if (*q != '.')
                    dotsOnly = 0;
            }
            if (dotsOnly)
                return 0;
            if (*p == '\0')
                break;
            part = p + 1;
        }
    }

    len = strlen(name);
    if (require_iwd_ext && !NetHardening_EndsWith(name, len, ".iwd"))
        return 0;

    return 1;
}

int NetHardening_ReferencedIwd(const char *name, const char *referencedNames)
{
    const char *p;
    const char *entry;
    size_t len;
    size_t stem;

    if (!name || !referencedNames)
        return 0;

    len = strlen(name);
    if (!NetHardening_EndsWith(name, len, ".iwd"))
        return 0;
    stem = len - 4;

    /* Server-only IWDs carry "_svr_" in their name. The 1.3 client never
     * asks for them (it skips them when it lists missing files). */
    for (p = name; *p; ++p) {
        if (NetHardening_Lower((unsigned char)p[0]) == '_' &&
            NetHardening_Lower((unsigned char)p[1]) == 's' &&
            NetHardening_Lower((unsigned char)p[2]) == 'v' &&
            NetHardening_Lower((unsigned char)p[3]) == 'r' &&
            NetHardening_Lower((unsigned char)p[4]) == '_')
            return 0;
    }

    p = referencedNames;
    for (;;) {
        size_t i;

        while (*p == ' ')
            ++p;
        if (*p == '\0')
            return 0;
        entry = p;
        while (*p && *p != ' ')
            ++p;
        if ((size_t)(p - entry) != stem)
            continue;
        for (i = 0; i < stem; ++i) {
            int a = NetHardening_Lower((unsigned char)entry[i]);
            int b = NetHardening_Lower((unsigned char)name[i]);
            if (a == '\\')
                a = '/';
            if (b == '\\')
                b = '/';
            if (a != b)
                break;
        }
        if (i == stem)
            return 1;
    }
}

static int NetHardening_HasScheme(const char *url, const char *scheme)
{
    size_t i;

    for (i = 0; scheme[i]; ++i) {
        if (NetHardening_Lower((unsigned char)url[i]) != scheme[i])
            return 0;
    }
    return 1;
}

int NetHardening_ValidUrl(const char *url)
{
    if (!url || url[0] == '\0')
        return 0;

    return NetHardening_HasScheme(url, "http://") || NetHardening_HasScheme(url, "https://") ||
           NetHardening_HasScheme(url, "ftp://");
}

int NetHardening_ReliableAckInWindow(int sequence, int acknowledge)
{
    /* Unsigned so that a far-off value cannot overflow the subtraction. An
     * acknowledgement ahead of the sequence gives a large difference too. */
    unsigned int behind = (unsigned int)sequence - (unsigned int)acknowledge;

    return behind <= 127u;
}

int NetHardening_PasswordMatches(const char *given, const char *expected)
{
    size_t givenLen;
    size_t expectedLen;
    size_t i;
    unsigned int diff;

    if (!given || !expected || expected[0] == '\0')
        return 0;

    givenLen = strlen(given);
    expectedLen = strlen(expected);
    diff = givenLen != expectedLen;
    /* Every byte of the expected password is read whatever the input. */
    for (i = 0; i < expectedLen; ++i) {
        unsigned char g = i < givenLen ? (unsigned char)given[i] : 0;
        diff |= (unsigned int)(g ^ (unsigned char)expected[i]);
    }
    return diff == 0;
}

typedef struct {
    int lastTimeMsec;
    float tokens;
    byte ip[4];
    byte inUse;
} nh_bucket_t;

#define NH_ADDR_BUCKETS 256

static nh_bucket_t nh_addrBuckets[NH_ADDR_BUCKETS];
static int nh_globalLastMsec;
static float nh_globalTokens;
static int nh_initialized;

#define NH_ADDR_PERIOD_MSEC 100
#define NH_ADDR_BURST 8.0f

#define NH_GLOBAL_PERIOD_MSEC 20
#define NH_GLOBAL_BURST 100.0f

static void NetHardening_RateInit(int nowMsec)
{
    int i;
    for (i = 0; i < NH_ADDR_BUCKETS; ++i) {
        nh_addrBuckets[i].inUse = 0;
        nh_addrBuckets[i].tokens = 0.0f;
        nh_addrBuckets[i].lastTimeMsec = nowMsec;
    }
    nh_globalLastMsec = nowMsec;
    nh_globalTokens = NH_GLOBAL_BURST;
    nh_initialized = 1;
}

static int NetHardening_BucketTake(float *tokens, int *lastMsec, int nowMsec,
                                   int periodMsec, float burst)
{
    int elapsed = nowMsec - *lastMsec;
    float refill;

    if (elapsed < 0)
        elapsed = periodMsec;

    refill = (float)elapsed / (float)periodMsec;
    *tokens += refill;
    if (*tokens > burst)
        *tokens = burst;
    *lastMsec = nowMsec;

    if (*tokens >= 1.0f) {
        *tokens -= 1.0f;
        return 1;
    }
    return 0;
}

static nh_bucket_t *NetHardening_FindAddrBucket(const byte ip[4], int nowMsec)
{
    unsigned int hash;
    int i, slot;
    nh_bucket_t *oldest = 0;
    int oldestTime = 0;

    (void)nowMsec;
    hash = (unsigned int)ip[0] * 2654435761u;
    hash ^= (unsigned int)ip[1] * 40503u;
    hash ^= (unsigned int)ip[2] * 2246822519u;
    hash ^= (unsigned int)ip[3] * 3266489917u;
    slot = (int)(hash % NH_ADDR_BUCKETS);

    for (i = 0; i < 8; ++i) {
        int idx = (slot + i) & (NH_ADDR_BUCKETS - 1);
        nh_bucket_t *b = &nh_addrBuckets[idx];

        if (b->inUse &&
            b->ip[0] == ip[0] && b->ip[1] == ip[1] &&
            b->ip[2] == ip[2] && b->ip[3] == ip[3])
            return b;

        if (!b->inUse)
            return b;

        if (oldest == 0 || b->lastTimeMsec < oldestTime) {
            oldest = b;
            oldestTime = b->lastTimeMsec;
        }
    }

    return oldest ? oldest : &nh_addrBuckets[slot];
}

int NetHardening_SVC_RateLimit(int nowMsec)
{
    if (!nh_initialized)
        NetHardening_RateInit(nowMsec);

    if (NetHardening_BucketTake(&nh_globalTokens, &nh_globalLastMsec, nowMsec,
                                NH_GLOBAL_PERIOD_MSEC, NH_GLOBAL_BURST))
        return 0;

    return 1;
}

int NetHardening_SVC_RateLimitAddress(netadr_t from, int nowMsec)
{
    nh_bucket_t *b;

    if (from.type != NA_IP)
        return 0;

    if (!nh_initialized)
        NetHardening_RateInit(nowMsec);

    b = NetHardening_FindAddrBucket(from.ip, nowMsec);

    if (!b->inUse ||
        b->ip[0] != from.ip[0] || b->ip[1] != from.ip[1] ||
        b->ip[2] != from.ip[2] || b->ip[3] != from.ip[3]) {

        b->inUse = 1;
        b->ip[0] = from.ip[0];
        b->ip[1] = from.ip[1];
        b->ip[2] = from.ip[2];
        b->ip[3] = from.ip[3];
        b->tokens = NH_ADDR_BURST;
        b->lastTimeMsec = nowMsec;
    }

    if (NetHardening_BucketTake(&b->tokens, &b->lastTimeMsec, nowMsec,
                                NH_ADDR_PERIOD_MSEC, NH_ADDR_BURST))
        return 0;

    return 1;
}

const char *NetHardening_RunValue(void)
{
    static char text[17];
    static int asked;
    unsigned int value[2];
    int i;

    if (asked)
        return text;
    asked = 1;
#ifdef _WIN32
    if (rand_s(&value[0]) != 0 || rand_s(&value[1]) != 0)
        return text;
#else
    {
        FILE *file = fopen("/dev/urandom", "rb");
        size_t got;

        if (!file)
            return text;
        setvbuf(file, NULL, _IONBF, 0);
        got = fread(value, 1, sizeof(value), file);
        fclose(file);
        if (got != sizeof(value))
            return text;
    }
#endif
    for (i = 0; i < 16; ++i)
        text[i] = "0123456789abcdef"[(value[i >> 3] >> ((i & 7) * 4)) & 15];
    return text;
}
