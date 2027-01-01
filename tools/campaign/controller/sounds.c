/* Only WAV timing and alias names go to the simulation. The renderer
   still reads the actual sounds from the player's own installation. */
#include "records.h"
#include <ctype.h>
#include <stdlib.h>
#include <string.h>

typedef struct Alias {
    struct Alias *next, *collision;
    char name[128];
    unsigned ticks, group;
} Alias;

typedef struct {
    char spec[481];
    Alias *first, *last;
} Bank;

typedef struct {
    Bank banks[1024];
    unsigned count, names;
    Alias *index[16384];
} Sounds;

static int Duration(const SpMember *m, unsigned *ticks)
{
    *ticks = 0;
    if (!m || m->size < 12) return 1;
    unsigned char *data = SpReadPrefix(m, 65536 + 8);
    if (!data) return 0;
    if (!memcmp(data, "RIFF", 4) && !memcmp(data + 8, "WAVE", 4)) {
        uint32_t rate = 0;
        for (unsigned pos = 12; pos < 65536 && pos + 8 <= m->size;) {
            const unsigned char *header = data + pos;
            uint32_t length = SpWord(header + 4);
            pos += 8;
            if (length > m->size - pos) break;
            if (!memcmp(header, "data", 4)) {
                if (rate) *ticks = ((uint64_t)length * 20 + rate - 1) / rate;
                break;
            }
            if (length > 65536) break;
            if (!memcmp(header, "fmt ", 4) && length >= 16) {
                if (pos + 12 > 65536 + 8) break;
                if (data[pos] == 1 && data[pos+1] == 0) rate = SpWord(data + pos + 8);
            }
            pos += length + (length & 1);
        }
    }
    free(data);
    return 1;
}

/* Return the next row in place, unquoting CSV without splitting an
   embedded comma, escaped double quote or line break. */
static int Row(char **input, char **fields, int capacity)
{
    char *p = *input, *out = p;
    int count = 0;
    if (!*p) return 0;
    for (;;) {
        if (count == capacity) return -1;
        fields[count++] = out;
        if (*p == '"') {
            ++p;
            while (*p) {
                if (*p == '"') {
                    ++p;
                    if (*p != '"') break;
                }
                *out++ = *p++;
            }
        }
        while (*p && *p != ',' && *p != '\n' && *p != '\r') *out++ = *p++;
        char separator = *p;
        if (separator) ++p;
        if (separator == '\r' && *p == '\n') ++p;
        *out++ = 0;
        if (separator != ',') break;
    }
    *input = p;
    return count;
}

static char *Normalize(char *text)
{
    char *out = text;
    int space = 0;
    for (char *p = text; *p; ++p) {
        if (isspace((unsigned char)*p)) { space = out != text; continue; }
        if (space) *out++ = ' ';
        space = 0;
        *out++ = *p;
    }
    *out = 0;
    SpLower(text);
    return text;
}

static int Add(Sounds *sounds, const SpStock *stock, char *name, const char *spec, char *wave)
{
    if (!SpTokenValid(Normalize(name), 127, "./-")) return 1;
    if (*spec && !SpTokenValid(spec, 480, "! -")) return 0;
    unsigned group = 0;
    while (group < sounds->count && strcmp(sounds->banks[group].spec, spec)) ++group;
    if (group == 1024) return 0;
    Bank *bank = sounds->banks + group;
    if (group == sounds->count) {
        strcpy(bank->spec, spec);
        ++sounds->count;
    }
    unsigned hash = group;
    for (char *p = name; *p; ++p) hash = hash * 33 + (unsigned char)*p;
    /* Include the bank in equality, even when two bank hashes collide. */
    unsigned slot = hash % 16384;
    for (Alias *a = sounds->index[slot]; a; a = a->collision)
        if (a->group == group && !strcmp(a->name, name)) return 1;
    if (sounds->names++ == 131072) return 0;
    Alias *alias = calloc(1, sizeof(*alias));
    if (!alias) return 0;
    alias->group = group;
    strcpy(alias->name, name);
    alias->collision = sounds->index[slot];
    sounds->index[slot] = alias;
    if (bank->last) bank->last->next = alias;
    else bank->first = alias;
    bank->last = alias;
    if (wave) {
        SpLower(wave);
        for (char *p = wave; *p; ++p) if (*p == '\\') *p = '/';
        size_t n = strlen(wave);
        if (n >= 4 && n < 1018 && !strcmp(wave+n-4, ".wav")) {
            char key[1024] = "sound/";
            memcpy(key + 6, wave, n + 1);
            return Duration(SpFindMember(stock, key), &alias->ticks);
        }
    }
    return 1;
}

static int Table(Sounds *sounds, const SpStock *stock, char *csv)
{
    char *fields[256];
    int count, title = 0, name = -1, spec = -1, wave = -1;
    while ((count = Row(&csv, fields, 256)) > 0) {
        if (!*fields[0] || *fields[0] == '#') continue;
        if (!title) {
            for (int i = 0; i < count; ++i) {
                SpLower(fields[i]);
                if (!strcmp(fields[i], "name")) name = i;
                if (!strcmp(fields[i], "loadspec")) spec = i;
                if (!strcmp(fields[i], "file")) wave = i;
            }
            title = 1;
            continue;
        }
        if (name < 0 || name >= count) continue;
        if (!Add(sounds, stock, fields[name],
                 spec < 0 || spec >= count ? "" : Normalize(fields[spec]),
                 wave < 0 || wave >= count ? NULL : fields[wave])) return 0;
    }
    return count == 0;
}

int SpSounds(SpBuffer *out, const SpStock *stock)
{
    Sounds *sounds = calloc(1, sizeof(*sounds));
    if (!sounds) return 0;
    int ok = 1;
    for (unsigned pack = 0; ok && pack < stock->numbered; ++pack) {
        for (unsigned i = 0; ok && i < stock->count; ++i) {
            const SpMember *m = stock->members + i;
            if (m->pack != pack || strncmp(m->key, "soundaliases/", 13)) continue;
            if (strcmp(m->key + strlen(m->key) - 4, ".csv")) continue;
            char *data = (char *)SpReadMember(m, 16 * SP_MIB);
            ok = data && strlen(data) == m->size && Table(sounds, stock, data);
            free(data);
        }
    }
    for (unsigned i = 0; i < sounds->count; ++i) {
        Bank *bank = sounds->banks + i;
        if (ok) SpFormat(out, "bank %s\n", bank->spec);
        for (Alias *alias = bank->first; alias;) {
            Alias *next = alias->next;
            if (ok) SpFormat(out, "alias %s %u\n", alias->name, alias->ticks);
            free(alias);
            alias = next;
        }
    }
    free(sounds);
    return ok && !out->failed;
}
