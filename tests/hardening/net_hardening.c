/* The network input checks in src/PC/qcommon/net_hardening.c. The names that
 * must pass are the shapes a 1.3 or CoD2x client and server really use: map
 * and mod IWDs with the characters custom IWD names carry, a local copy saved
 * with its checksum, the ".tmp" file a download is written to, and the
 * addresses of a 1.3 download redirect. */
#include "common_types.h"
#include "PC/qcommon/net_hardening.h"
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>

static int failures;

#define CHECK(expr)                                                        \
    do {                                                                   \
        if (!(expr)) {                                                     \
            fprintf(stderr, "%s:%d: failed: %s\n", __FILE__, __LINE__, #expr); \
            ++failures;                                                    \
        }                                                                  \
    } while (0)

static const char *const goodIwds[] = {
    "main/zzz_mp_toujane_v2.iwd",
    "main/zpam333.iwd",
    "main/zpam_v3.3.3.iwd",
    "mods/pam/zz_pam206.iwd",
    "mods/my mod/zz map.iwd",
    "main/z_custom-map_[beta].iwd",
    "main/zzz_mp_harbor_night!.iwd",
    "main/ZZ_UPPER.IWD",
    "main/zz_map+fix#2&co$(1),=x'y.iwd",
    "main/zz.map..v2.iwd",
    "main/~zz_tilde.iwd",
    "main/zz_caf\xe8.iwd",
    "main/iw_CoD2x_01.iwd",
    "main/localized_english_zz.iwd",
    "main/zzz_mp_toujane_v2.1a2b3c4d.iwd",
    "mods\\pam\\zz_pam206.iwd",
    "zz_at_root.iwd",
};

static const char *const goodTemps[] = {
    "main/zzz_mp_toujane_v2.iwd.tmp",
    "main/zzz_mp_toujane_v2.1a2b3c4d.iwd.tmp",
    "mods/pam/zz_pam206.iwd.tmp",
};

static const char *const badNames[] = {
    "",
    "/etc/passwd.iwd",
    "\\\\server\\share\\x.iwd",
    "C:/games/x.iwd",
    "C:x.iwd",
    "main/../config_mp_server.iwd",
    "../x.iwd",
    "..\\x.iwd",
    "main\\..\\..\\x.iwd",
    "main/../../x.iwd",
    "main/.../x.iwd",
    "main/./x.iwd",
    "./x.iwd",
    "main/..",
    "..",
    "main/x.iwd:stream.iwd",
    "main/x\n.iwd",
    "main/x\t.iwd",
    "main/x\x7f.iwd",
};

static const char *const notIwds[] = {
    "main/config_mp_server.cfg",
    "main/config_mp.cfg",
    "main/x.iwdx",
    "main/x.iwd.tmp",
    "main/iwd",
    "main/players/someone/config_mp.cfg",
    "main/console_mp.log",
};

static void test_names(void)
{
    size_t i;

    for (i = 0; i < sizeof(goodIwds) / sizeof(goodIwds[0]); ++i) {
        CHECK(NetHardening_ValidDownloadName(goodIwds[i], 1));
        CHECK(NetHardening_ValidDownloadName(goodIwds[i], 0));
    }
    for (i = 0; i < sizeof(goodTemps) / sizeof(goodTemps[0]); ++i)
        CHECK(NetHardening_ValidDownloadName(goodTemps[i], 0));
    for (i = 0; i < sizeof(badNames) / sizeof(badNames[0]); ++i) {
        CHECK(!NetHardening_ValidDownloadName(badNames[i], 1));
        CHECK(!NetHardening_ValidDownloadName(badNames[i], 0));
    }
    for (i = 0; i < sizeof(notIwds) / sizeof(notIwds[0]); ++i) {
        CHECK(!NetHardening_ValidDownloadName(notIwds[i], 1));
        CHECK(NetHardening_ValidDownloadName(notIwds[i], 0));
    }
    CHECK(!NetHardening_ValidDownloadName(NULL, 0));
}

static void test_referenced(void)
{
    /* sv_referencedIwdNames as a server builds it: one space between names. */
    const char *list = "main/iw_00 main/iw_01 main/zzz_mp_toujane_v2 mods/pam/zz_pam206 main/zz_svr_admin "
                       "main/ZZ_Mixed main/localized_english_iw00";

    CHECK(NetHardening_ReferencedIwd("main/zzz_mp_toujane_v2.iwd", list));
    CHECK(NetHardening_ReferencedIwd("mods/pam/zz_pam206.iwd", list));
    CHECK(NetHardening_ReferencedIwd("mods\\pam\\zz_pam206.iwd", list));
    CHECK(NetHardening_ReferencedIwd("main/zz_mixed.IWD", list));
    CHECK(NetHardening_ReferencedIwd("main/iw_00.iwd", list));
    CHECK(NetHardening_ReferencedIwd("main/zzz_mp_toujane_v2.iwd", "  main/zzz_mp_toujane_v2  "));

    CHECK(!NetHardening_ReferencedIwd("main/zz_svr_admin.iwd", list));
    CHECK(!NetHardening_ReferencedIwd("main/ZZ_SVR_ADMIN.iwd", list));
    CHECK(!NetHardening_ReferencedIwd("main/zzz_mp_toujane.iwd", list));
    CHECK(!NetHardening_ReferencedIwd("main/zzz_mp_toujane_v2x.iwd", list));
    CHECK(!NetHardening_ReferencedIwd("main/zzz_mp_toujane_v2", list));
    CHECK(!NetHardening_ReferencedIwd("main/zzz_mp_toujane_v2.cfg", list));
    CHECK(!NetHardening_ReferencedIwd("main/config_mp_server.cfg", list));
    CHECK(!NetHardening_ReferencedIwd("main/zzz_mp_toujane_v2.iwd", ""));
    CHECK(!NetHardening_ReferencedIwd(".iwd", list));
    CHECK(!NetHardening_ReferencedIwd(NULL, list));
    CHECK(!NetHardening_ReferencedIwd("main/iw_00.iwd", NULL));
}

static void test_urls(void)
{
    CHECK(NetHardening_ValidUrl("http://example.test/cod2/main/zzz_mp_toujane_v2.iwd"));
    CHECK(NetHardening_ValidUrl("HTTP://EXAMPLE.TEST/x.iwd"));
    CHECK(NetHardening_ValidUrl("https://example.test/x.iwd"));
    CHECK(NetHardening_ValidUrl("ftp://files.example.test/main/x.iwd"));
    CHECK(!NetHardening_ValidUrl("file:///etc/passwd"));
    CHECK(!NetHardening_ValidUrl("javascript:alert(1)"));
    CHECK(!NetHardening_ValidUrl("httpx://example.test/"));
    CHECK(!NetHardening_ValidUrl("http:/example.test/"));
    CHECK(!NetHardening_ValidUrl("main/x.iwd"));
    CHECK(!NetHardening_ValidUrl(""));
    CHECK(!NetHardening_ValidUrl(NULL));
}

static void test_ack_window(void)
{
    CHECK(NetHardening_ReliableAckInWindow(0, 0));
    CHECK(NetHardening_ReliableAckInWindow(5, 5));
    CHECK(NetHardening_ReliableAckInWindow(5, 0));
    CHECK(NetHardening_ReliableAckInWindow(200, 73));
    CHECK(NetHardening_ReliableAckInWindow(INT_MAX, INT_MAX - 127));
    CHECK(NetHardening_ReliableAckInWindow(INT_MIN + 3, INT_MAX));
    /* Sequence numbers count modulo 2^32, so -1 is just before 0. */
    CHECK(NetHardening_ReliableAckInWindow(0, -1));

    /* The old end, as the original already refused. */
    CHECK(!NetHardening_ReliableAckInWindow(200, 72));
    /* Ahead of the server: the values the original let through. */
    CHECK(!NetHardening_ReliableAckInWindow(5, 6));
    CHECK(!NetHardening_ReliableAckInWindow(5, INT_MAX));
    CHECK(!NetHardening_ReliableAckInWindow(5, INT_MIN));
    CHECK(!NetHardening_ReliableAckInWindow(-5, 0));
    CHECK(!NetHardening_ReliableAckInWindow(100, 1000000));
}

static void test_passwords(void)
{
    CHECK(NetHardening_PasswordMatches("secret", "secret"));
    CHECK(NetHardening_PasswordMatches("a b \"c\"", "a b \"c\""));
    CHECK(!NetHardening_PasswordMatches("secreT", "secret"));
    CHECK(!NetHardening_PasswordMatches("secre", "secret"));
    CHECK(!NetHardening_PasswordMatches("secrets", "secret"));
    CHECK(!NetHardening_PasswordMatches("", "secret"));
    /* An empty password set on the server never matches, not even "". */
    CHECK(!NetHardening_PasswordMatches("", ""));
    CHECK(!NetHardening_PasswordMatches("x", ""));
    CHECK(!NetHardening_PasswordMatches(NULL, "secret"));
    CHECK(!NetHardening_PasswordMatches("secret", NULL));
}

static netadr_t address(int last)
{
    netadr_t adr;
    memset(&adr, 0, sizeof(adr));
    adr.type = NA_IP;
    adr.ip[0] = 203;
    adr.ip[1] = 0;
    adr.ip[2] = 113;
    adr.ip[3] = (byte)last;
    return adr;
}

static void test_rate_limit(void)
{
    netadr_t one = address(1);
    netadr_t two = address(2);
    netadr_t loop;
    int i;
    int now = 100000;
    int allowed = 0;

    /* A browser asking once, and a host polling twice a second, are never
       refused. */
    for (i = 0; i < 40; ++i)
        CHECK(!NetHardening_SVC_RateLimitAddress(one, now + i * 500));
    now += 40 * 500 + 1000;

    /* A burst of eight from one address, then one each 100 ms. */
    for (i = 0; i < 8; ++i)
        CHECK(!NetHardening_SVC_RateLimitAddress(two, now));
    CHECK(NetHardening_SVC_RateLimitAddress(two, now));
    CHECK(!NetHardening_SVC_RateLimitAddress(one, now));
    CHECK(!NetHardening_SVC_RateLimitAddress(two, now + 100));
    CHECK(NetHardening_SVC_RateLimitAddress(two, now + 100));

    memset(&loop, 0, sizeof(loop));
    loop.type = NA_LOOPBACK;
    for (i = 0; i < 50; ++i)
        CHECK(!NetHardening_SVC_RateLimitAddress(loop, now));

    /* Fifty a second in all, with a burst of a hundred. */
    now += 10000;
    for (i = 0; i < 200; ++i)
        allowed += !NetHardening_SVC_RateLimit(now);
    CHECK(allowed == 100);
    CHECK(!NetHardening_SVC_RateLimit(now + 20));
    CHECK(NetHardening_SVC_RateLimit(now + 20));
}

int main(void)
{
    test_names();
    test_referenced();
    test_urls();
    test_ack_window();
    test_passwords();
    test_rate_limit();
    if (failures) {
        fprintf(stderr, "%d checks failed\n", failures);
        return 1;
    }
    return 0;
}
