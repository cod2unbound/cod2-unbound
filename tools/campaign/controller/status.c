/* The launchers accept one small JSON object. Nothing from the command
   stream, filesystem or save file is ever interpreted as display text. */
#include "status.h"
#include "records.h"
#include <ctype.h>
#include <inttypes.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

typedef struct {
    const char *label;
    char value[129];
} Title;

static int Space(unsigned char c)
{
    return isspace(c) || c == 0xa0 || (c >= 28 && c <= 31);
}

static void Text(char *dst, const char *p, const char *end)
{
    unsigned n = 0;
    int space = 0;
    for (; p < end && n < 128; ++p) {
        if (Space(*p)) { space = n > 0; continue; }
        if (space) dst[n++] = ' ';
        if (n < 128) dst[n++] = *p;
        space = 0;
    }
    dst[n] = 0;
}

static int Words(Title *titles, const SpInstall *game)
{
    enum { COUNT = SP_CHOICES + SP_CHAPTERS };
    for (unsigned i = 0; i < COUNT; ++i)
        titles[i].label = i < SP_CHOICES ? game->menu.choices[i].label : game->menu.labels[13+i-SP_CHOICES];
    for (unsigned i = 0; i < game->stock.languages; ++i) {
        char *data = (char *)SpReadMember(game->stock.strings+i, 4*SP_MIB);
        if (!data) return 0;
        for (char *p = data; p && *p; p = strchr(p, '\n')) {
            while (isspace((unsigned char)*p)) ++p;
            if (strncasecmp(p, "REFERENCE", 9) || !isspace((unsigned char)p[9])) continue;
            p += 9;
            while (isspace((unsigned char)*p)) ++p;
            char *key = p;
            while (isalnum((unsigned char)*p) || *p == '_') ++p;
            size_t n = p-key;
            if (!n || !isspace((unsigned char)*p)) continue;
            while (isspace((unsigned char)*p)) ++p;
            if (strncasecmp(p, "LANG_ENGLISH", 12) || (p[12] != ' ' && p[12] != '\t')) continue;
            p += 12;
            while (*p == ' ' || *p == '\t') ++p;
            if (*p != '"') continue;
            ++p;
            char *end = p + strcspn(p, "\r\n");
            while (end > p && end[-1] != '"') --end;
            if (end <= p+2) continue;
            for (unsigned j = 0; j < COUNT; ++j) {
                const char *label = titles[j].label;
                if (!strncmp(label, "@MENU_", 6) && strlen(label+6) == n && !strncmp(label+6, key, n))
                    Text(titles[j].value, p, end-1);
            }
        }
        free(data);
    }
    return 1;
}

static void String(SpBuffer *out, const Title *title, const char *fallback, unsigned number)
{
    static const unsigned cp1252[] = {
        0x20ac,0xfffd,0x201a,0x192,0x201e,0x2026,0x2020,0x2021,
        0x2c6,0x2030,0x160,0x2039,0x152,0xfffd,0x17d,0xfffd,
        0xfffd,0x2018,0x2019,0x201c,0x201d,0x2022,0x2013,0x2014,
        0x2dc,0x2122,0x161,0x203a,0x153,0xfffd,0x17e,0x178
    };
    SpBytes(out, "\"", 1);
    if (!title->value[0]) SpFormat(out, "%s %u", fallback, number);
    for (const unsigned char *p = (const unsigned char *)title->value; *p; ++p) {
        unsigned code = *p >= 128 && *p < 160 ? cp1252[*p-128] : *p;
        if (code < 32 || code > 126) SpFormat(out, "\\u%04x", code);
        else {
            if (code == '"' || code == '\\') SpBytes(out, "\\", 1);
            SpBytes(out, p, 1);
        }
    }
    SpBytes(out, "\"", 1);
}

void SpStatusState(SpBuffer *out, const char *state)
{
    SpFormat(out, "{\"version\": 1, \"state\": \"%s\"}\n", state);
}

int SpStatus(SpBuffer *out, const SpInstall *game, const SpProfile *profile, int64_t stamp)
{
    if (profile->state != SP_OK && profile->state != SP_MISSING) {
        SpStatusState(out, profile->state == SP_VERSION ? "version" :
                      profile->state == SP_CONTENT ? "content" : "damaged");
        return !out->failed;
    }
    size_t start = out->size;
    Title titles[SP_CHOICES + SP_CHAPTERS] = {0};
    if (!Words(titles, game)) return 0;
    const SpProgress *p = &profile->progress;
    const SpChoices *menu = &game->menu;
    int resume = SpCanContinue(profile);
    int checkpoint = resume && profile->tick;
    SpFormat(out, "{\"version\": 1, \"state\": \"ready\", \"resume\": ");
    if (resume) {
        int button = SpButton(menu, p->stage, 1);
        SpFormat(out, "%d", button < 0 ? SP_CHOICES : button);
    } else SpFormat(out, "null");
    SpFormat(out, ", \"skill\": %u, \"saved\": %" PRId64 ", \"checkpoint\": %s, \"revision\": ",
             p->skill, resume ? stamp/1000000000 : (int64_t)0, checkpoint ? "true" : "false");
    if (checkpoint) SpFormat(out, "%" PRId64, stamp);
    else SpFormat(out, "null");
    SpFormat(out, ", \"missions\": [");
    for (unsigned i = 0; i < SP_CHOICES; ++i) {
        unsigned stage = menu->choices[i].level, page = game->stages.pages[stage];
        SpFormat(out, "%s{\"title\": ", i ? ", " : "");
        String(out, titles+i, "Mission", i+1);
        SpFormat(out, ", \"chapter\": ");
        String(out, titles+SP_CHOICES+page-1, "Chapter", page);
        SpFormat(out, ", \"unlocked\": %s, \"rank\": %u}",
                 SpUnlocked(&game->stages.order, p, stage) ? "true" : "false", p->best[stage]);
    }
    SpFormat(out, "]}\n");
    return !out->failed && out->size - start <= 65536;
}
