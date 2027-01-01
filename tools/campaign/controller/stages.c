/* Read mission declarations as data. No command from an archive is run. */
#include "stages.h"
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char *Skip(const char *p)
{
    while (isspace((unsigned char)*p)) ++p;
    return p;
}

static int Name(const char *p, char name[SP_MAP_BYTES])
{
    p = Skip(p);
    if (*p != '"') return 0;
    ++p;
    size_t n = strspn(p, "abcdefghijklmnopqrstuvwxyz0123456789_-");
    if (!n || n >= SP_MAP_BYTES || p[n] != '"') return 0;
    memcpy(name, p, n);
    name[n] = 0;
    return 1;
}

static int Declarations(SpStages *levels, char *script)
{
    unsigned count = 0, chapters = 0, pages = 0, first = 0;
    SpStage *stages = levels->order.stages;
    for (char *p = script; *p; ++p)
        if (*p >= 'A' && *p <= 'Z') *p += 'a' - 'A';
    for (const char *p = script; *p;) {
        if (!strncmp(p, "//", 2)) { p += strcspn(p, "\n"); continue; }
        if (!strncmp(p, "/*", 2)) {
            p = strstr(p + 2, "*/");
            if (!p) return 0;
            p += 2;
            continue;
        }
        if (*p == '"') {
            for (++p; *p && *p != '"'; ++p)
                if (*p == '\\' && p[1]) ++p;
            if (*p) ++p;
            continue;
        }
        if (!isalnum((unsigned char)*p) && *p != '_') { ++p; continue; }
        const char *start = p;
        while (isalnum((unsigned char)*p) || *p == '_') ++p;
        size_t length = p - start;
        const char *arg = Skip(p);
        if (*arg != '(') continue;
        arg = Skip(arg + 1);
        if (length == 13 && !memcmp(start, "createmission", 13) && isdigit((unsigned char)*arg)) {
            char *end;
            unsigned long page = strtoul(arg, &end, 10);
            if (chapters >= SP_CHAPTERS || count >= SP_VICTORY || page >= SP_CHAPTERS ||
                (pages & (1u << page)) || *Skip(end) != ',') return 0;
            pages |= 1u << page;
            first = count++;
            stages[first].chapter = chapters++;
            levels->pages[first] = (unsigned)page + 1;
            if (!Name(Skip(end) + 1, stages[first].name)) return 0;
        } else if (length == 8 && !memcmp(start, "addlevel", 8) && *arg == '"') {
            if (!chapters || count >= SP_VICTORY || count - first > 5 ||
                !Name(arg, stages[count].name)) return 0;
            stages[count].chapter = chapters - 1;
            stages[count].level = count - first;
            stages[count].requires = stages[first].requires;
            levels->pages[count++] = levels->pages[first];
        } else if (length == 9 && !memcmp(start, "addprereq", 9) && isdigit((unsigned char)*arg)) {
            char *end;
            unsigned long prerequisite = strtoul(arg, &end, 10);
            if (!chapters || prerequisite >= chapters - 1 || *Skip(end) != ')') return 0;
            for (unsigned i = first; i < count; ++i)
                stages[i].requires |= 1u << prerequisite;
        }
    }
    if (count != SP_VICTORY || chapters != SP_CHAPTERS) return 0;
    stages[SP_VICTORY] = (SpStage){"movie_victory", SP_CHAPTERS, 0, 0};
    stages[SP_CREDITS] = (SpStage){"credits", SP_CHAPTERS, 0, 0};
    return SpOrderValid(&levels->order);
}

int SpReadStages(SpStages *levels, const SpStock *stock)
{
    *levels = (SpStages){0};
    char *script = (char *)SpReadMember(SpFindMember(stock, "maps/_endmission.gsc"), SP_MIB);
    int ok = script && Declarations(levels, script);
    free(script);
    if (!ok) return 0;
    unsigned maps = 0;
    for (unsigned i = 0; i < stock->count; ++i) {
        const char *key = stock->members[i].key;
        if (strncmp(key, "maps/", 5)) continue;
        size_t n = strspn(key + 5, "abcdefghijklmnopqrstuvwxyz0123456789_-");
        if (n && !strcmp(key + 5 + n, ".d3dbsp")) ++maps;
    }
    if (maps != SP_STAGES) return 0;
    for (unsigned i = 0; i < SP_STAGES; ++i) {
        char key[SP_MAP_BYTES + 16];
        snprintf(key, sizeof(key), "maps/%s.d3dbsp", levels->order.stages[i].name);
        levels->maps[i] = SpFindMember(stock, key);
        if (!levels->maps[i]) return 0;
    }
    return 1;
}

static int Fields(SpBuffer *out, const unsigned char *p, const unsigned char *end)
{
    while (p < end && (p = memchr(p, '"', end - p))) {
        const unsigned char *key = p + 1, *last = memchr(key, '"', end - key);
        if (!last) break;
        p = last + 1;
        while (p < end && isspace(*p)) ++p;
        if (last == key || p == end || *p != '"') { p = key; continue; }
        const unsigned char *value = p + 1, *close = memchr(value, '"', end - value);
        if (!close) break;
        if (memchr(key, 0, last - key) || memchr(value, 0, close - value)) return 0;
        SpBytes(out, key, last - key);
        SpBytes(out, "", 1);
        SpBytes(out, value, close - value);
        SpBytes(out, "", 1);
        p = close + 1;
    }
    SpBytes(out, "", 1);
    return !out->failed;
}

int SpEntities(SpBuffer *packet, const SpMember *map)
{
    unsigned char *data = SpReadMember(map, 192 * SP_MIB);
    if (!data) return 0;
    SpBuffer fields = {0};
    int ok = 0;
    if (map->size < 320 || memcmp(data, "IBSP\4\0\0\0", 8)) goto done;
    uint32_t size = SpWord(data + 8 + 37 * 8), offset = SpWord(data + 12 + 37 * 8);
    if (offset < 320 || offset > map->size || size > map->size - offset) goto done;
    const unsigned char *start = NULL;
    for (const unsigned char *p = data + offset, *end = p + size; p < end; ++p) {
        if (*p == '{') start = p + 1;
        if (*p == '}' && start) {
            if (!Fields(&fields, start, p)) goto done;
            start = NULL;
        }
    }
    char header[64];
    int length = snprintf(header, sizeof(header), "entities %zu\n", fields.size);
    SpBytes(packet, header, length);
    SpBytes(packet, fields.data, fields.size);
    ok = !packet->failed;
done:
    SpClear(&fields);
    free(data);
    return ok;
}
