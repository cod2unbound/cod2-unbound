/* The address of a web page a server sends (src/PC/client_mp/cl_web_address.c):
 * what is refused, and what the player is shown as the host. */
#include "PC/client_mp/cl_web_address.h"
#include <stdio.h>
#include <string.h>

static int failures;

static void address(const char *text, const char *host)
{
    webAddress_t got;
    int valid = CL_CheckWebAddress(text, &got);
    if (valid != (host != NULL) || strcmp(got.host, host ? host : "") || strcmp(got.text, host ? text : "")) {
        fprintf(stderr, "%s: %s, host '%s', address '%s'\n", text ? text : "(null)",
                valid ? "taken" : "refused", got.host, got.text);
        ++failures;
    }
}

static void name(const char *text, int size, const char *expected)
{
    char got[128];
    CL_PlainFileName(got, size, text);
    if (strcmp(got, expected)) {
        fprintf(stderr, "file name: got '%s', expected '%s'\n", got, expected);
        ++failures;
    }
}

int main(void)
{
    static const char *const refused[] = {
        "", "maps.example.net/a.iwd", "ftp://maps.example.net/a.iwd", "file:///etc/hosts",
        "javascript:alert(1)", "httpx://maps.example.net/", "http:/maps.example.net/", "http:maps.example.net",
        " http://maps.example.net/", "steam://run/2630", "https//maps.example.net",
        /* No host. */
        "http://", "https:///a.iwd", "http://?a", "http://#a", "http://:80/", "http://./", "http://.example.net/",
        "http://-example.net/", "http://maps..example.net/",
        /* A name or a password that poses as the host. */
        "https://known.example@other.example/", "https://known.example:80@other.example/",
        "https://a:b@other.example/", "https://@other.example/", "https://known.example%2f@other.example/",
        "https://known.example\\@other.example/",
        /* A port that is none. */
        "http://maps.example.net:/", "http://maps.example.net:0/", "http://maps.example.net:65536/",
        "http://maps.example.net:123456/", "http://maps.example.net:80a/", "http://maps.example.net:+80/",
        /* Characters. */
        "http://maps.example.net/a b", "http://maps.example.net/a\nb", "http://maps.example.net/a\tb",
        "http://maps.example.net/a\x7f", "http://maps.example.net/\x01", "http://maps.example.net/a\"b",
        "http://maps.example.net/a'b", "http://maps.example.net/a`b", "http://maps.example.net/a\\b",
        "http://maps.example.net\\a", "http://maps.example.net/^1red", "http://^1maps.example.net/",
        "http://maps.example.net/\xe9", "http://m\xd0\xb0ps.example.net/", "http://maps.example.net/<a>",
        "http://maps.example.net/a|b", "http://maps.example.net/{a}", "http://maps.example.net/%",
        "http://maps.example.net/%2", "http://maps.example.net/%zz", "http://maps%2eexample.net/",
        "http://maps.example.net/\x14MENU_YES",
        /* Not an address between brackets. */
        "http://[::1/", "http://[]/", "http://[known.example]/", "http://[::1]a/",
    };
    char longest[300];
    size_t i;

    for (i = 0; i < sizeof(refused) / sizeof(refused[0]); ++i)
        address(refused[i], NULL);
    address(NULL, NULL);

    address("https://maps.example.net/cod2/coastal_pack.iwd", "maps.example.net");
    address("http://maps.example.net", "maps.example.net");
    address("HTTPS://Maps.Example.NET/A", "Maps.Example.NET");
    address("http://maps.example.net:8080/a", "maps.example.net");
    address("http://maps.example.net:65535", "maps.example.net");
    address("http://maps.example.net?file=a&b=%20c", "maps.example.net");
    address("http://maps.example.net#part", "maps.example.net");
    address("http://127.0.0.1:28080/get-the-map.html", "127.0.0.1");
    address("http://[::1]:8080/a", "[::1]");
    address("https://xn--mps-5cd.example.net/", "xn--mps-5cd.example.net");
    address("https://my_maps.example.net/~me/a-b_c.iwd;v=1,2", "my_maps.example.net");
    /* An '@' or a second address after the host changes nothing: the host is what opens. */
    address("https://other.example/@known.example", "other.example");
    address("https://other.example/https://known.example/", "other.example");
    address("https://known.example.other.example/", "known.example.other.example");

    /* The longest that is kept, and one more. */
    memset(longest, 'a', sizeof(longest));
    memcpy(longest, "http://b/", 9);
    longest[255] = '\0';
    address(longest, "b");
    longest[255] = 'a';
    longest[256] = '\0';
    address(longest, NULL);

    name("main/coastal_pack.iwd", 128, "main/coastal_pack.iwd");
    name("^1red^7.iwd", 128, "red.iwd");
    name("a^b^^1c^", 128, "abc");
    name("a\n\r\t\x01\x14\x15\x7f.iwd", 128, "a.iwd");
    name("caf\xe9.iwd", 128, "caf?.iwd");
    name("abcdef", 4, "abc");
    name("", 128, "");

    if (failures)
        fprintf(stderr, "%d checks failed\n", failures);
    return failures != 0;
}
