/* The address of a web page a server wants the player to open. A stranger wrote it,
   so only a plain http or https address passes: no name or password before the host
   (it can pose as the host), and only the characters an address may hold. Quotes,
   spaces, backslashes, control characters, colour codes ('^') and bytes above 126
   are all outside that set. */
#include "cl_web_address.h"
#include <string.h>

static int WebAddress_Digit(char c)
{
    return c >= '0' && c <= '9';
}

static int WebAddress_Hex(char c)
{
    return WebAddress_Digit(c) || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F');
}

static int WebAddress_LetterOrDigit(char c)
{
    return WebAddress_Digit(c) || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');
}

/* The length of "http://" or "https://" at the start, in either case, or 0. */
static int WebAddress_Scheme(const char *text)
{
    static const char scheme[] = "http";
    int i;

    for (i = 0; i < 4; ++i) {
        if (text[i] != scheme[i] && text[i] != scheme[i] - 32)
            return 0;
    }
    if (text[i] == 's' || text[i] == 'S')
        ++i;
    return strncmp(text + i, "://", 3) ? 0 : i + 3;
}

/* The length of the host at the start of text, or 0 when it is not a plain one. */
static int WebAddress_Host(const char *text)
{
    int i = 0;

    if (text[0] == '[') {
        int colons = 0;
        for (i = 1; WebAddress_Hex(text[i]) || text[i] == ':' || text[i] == '.'; ++i)
            colons += text[i] == ':';
        return text[i] == ']' && colons >= 2 ? i + 1 : 0;
    }
    if (!WebAddress_LetterOrDigit(text[0]))
        return 0;
    while (WebAddress_LetterOrDigit(text[i]) || text[i] == '-' || text[i] == '_' ||
           (text[i] == '.' && text[i + 1] != '.'))
        ++i;
    return i;
}

/* The length of ":port" at the start of text, 0 for none, -1 for a bad one. */
static int WebAddress_Port(const char *text)
{
    int i, port = 0;

    if (text[0] != ':')
        return 0;
    for (i = 1; WebAddress_Digit(text[i]) && i <= 5; ++i)
        port = port * 10 + (text[i] - '0');
    return port >= 1 && port <= 65535 ? i : -1;
}

int CL_CheckWebAddress(const char *text, webAddress_t *address)
{
    int length, scheme, host, port, i;

    memset(address, 0, sizeof(*address));
    if (!text || strlen(text) >= sizeof(address->text))
        return 0;
    length = (int)strlen(text);
    scheme = WebAddress_Scheme(text);
    if (!scheme)
        return 0;
    host = WebAddress_Host(text + scheme);
    if (!host)
        return 0;
    port = WebAddress_Port(text + scheme + host);
    if (port < 0)
        return 0;
    i = scheme + host + port;
    /* Only a path, a query or a fragment may follow. An '@' here means that what
       looked like the host was a name. */
    if (text[i] && text[i] != '/' && text[i] != '?' && text[i] != '#')
        return 0;
    for (; i < length; ++i) {
        if (text[i] == '%') {
            if (!WebAddress_Hex(text[i + 1]) || !WebAddress_Hex(text[i + 2]))
                return 0;
        } else if (!WebAddress_LetterOrDigit(text[i]) && !strchr("-._~:/?#[]@!$&()*+,;=", text[i])) {
            return 0;
        }
    }
    memcpy(address->text, text, (size_t)length);
    memcpy(address->host, text + scheme, (size_t)host);
    return 1;
}

void CL_PlainFileName(char *out, int size, const char *name)
{
    int length = 0;

    for (; *name && length < size - 1; ++name) {
        unsigned char c = (unsigned char)*name;
        if (c == '^') {
            /* The digit after it is the colour, not a part of the name. */
            if (WebAddress_Digit(name[1]))
                ++name;
        } else if (c >= 0x20 && c != 0x7f) {
            /* The game's fonts differ above 126 from language to language. */
            out[length++] = c > 126 ? '?' : (char)c;
        }
    }
    out[length] = '\0';
}
