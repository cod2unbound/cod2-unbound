/* Reproduce the import list the compiler consumes before it resolves
   native names. Strip comments and literals only from a working copy.
   The compiler receives the unmodified bytes in archive order. */
#include "records.h"
#include <ctype.h>
#include <stdlib.h>
#include <string.h>

enum { FILES = 2048, BUCKETS = 16384, NAMES = 65536, IMPORTS = 4096 };
typedef struct Symbol {
    struct Symbol *next;
    unsigned local, exported, external;
    char name[];
} Symbol;

typedef struct {
    const char *path;
    char *code;
    Symbol **definitions;
    unsigned count, capacity;
} Script;

typedef struct {
    Script scripts[FILES];
    Symbol *table[BUCKETS];
    unsigned count, symbols;
    size_t total;
    SpBuffer files;
} Catalogue;

static int Word(unsigned char c)
{
    return isalnum(c) || c == '_';
}

static char *Skip(char *p)
{
    while (isspace((unsigned char)*p)) ++p;
    return p;
}

static void Strip(char *text)
{
    char *out = text;
    for (char *p = text; *p;) {
        if (*p == '/' && p[1] == '/') {
            while (*p && *p != '\n') ++p;
        } else if (*p == '/' && p[1] == '*') {
            char *end = strstr(p+2, "*/");
            if (!end) { *out++ = *p++; continue; }
            p = end + 2;
        } else if (*p == '"') {
            ++p;
            while (*p && *p != '"') {
                if (*p == '\\' && p[1]) ++p;
                ++p;
            }
            if (*p) ++p;
        } else {
            *out++ = *p++;
            continue;
        }
        *out++ = ' ';
    }
    *out = 0;
    SpLower(text);
}

static Symbol *Lookup(Catalogue *c, const char *name, size_t n, int add)
{
    unsigned h = 0;
    for (size_t i = 0; i < n; ++i) h = h*33 + (unsigned char)name[i];
    Symbol **list = c->table + h % BUCKETS;
    for (Symbol *s = *list; s; s = s->next)
        if (!strncmp(s->name, name, n) && !s->name[n]) return s;
    if (!add || n > 127 || c->symbols == NAMES) return NULL;
    Symbol *s = calloc(1, sizeof(*s) + n + 1);
    if (!s) return NULL;
    ++c->symbols;
    memcpy(s->name, name, n);
    s->next = *list;
    *list = s;
    return s;
}

static int Scan(Catalogue *c, Script *file, unsigned scope)
{
    /* Pass zero collects definitions. Later passes can see all includes,
       even those which occur after the call or in a newer archive. */
    for (char *p = file->code; *p;) {
        if (!Word(*p)) { ++p; continue; }
        char *name = p;
        while (Word(*p)) ++p;
        char *args = Skip(p);
        if (*args != '(') continue;
        if (scope) {
            if (name != file->code && name[-1] == ':') continue;
            Symbol *s = Lookup(c, name, p-name, 0);
            if (s && s->local != scope) s->external = 1;
            continue;
        }
        ++args;
        while (Word(*args) || *args == ',' || isspace((unsigned char)*args)) ++args;
        if (*args != ')' || *Skip(args+1) != '{') continue;
        Symbol *s = Lookup(c, name, p-name, 1);
        if (!s) return 0;
        if (file->count == file->capacity) {
            unsigned cap = file->capacity ? 2 * file->capacity : 16;
            if (cap > NAMES) return 0;
            Symbol **defs = realloc(file->definitions, cap * sizeof(*defs));
            if (!defs) return 0;
            file->definitions = defs;
            file->capacity = cap;
        }
        file->definitions[file->count++] = s;
    }
    return 1;
}

static void Expose(Script *file, unsigned scope, int exported)
{
    for (unsigned i = 0; i < file->count; ++i) {
        Symbol *s = file->definitions[i];
        s->local = scope;
        if (exported) s->exported = 1;
    }
}

static int Compare(const void *a, const void *b)
{
    return strcmp(*(const char *const *)a, *(const char *const *)b);
}

static int Imports(SpBuffer *out, Catalogue *c)
{
    for (unsigned i = 0; i < c->count; ++i) {
        Script *file = c->scripts + i;
        Expose(file, i+1, 0);
        for (char *p = file->code; (p = strstr(p, "#include"));) {
            p += 8;
            if (!isspace((unsigned char)*p)) continue;
            char *name = Skip(p);
            p = name;
            while (Word(*p) || *p == '/' || *p == '\\') {
                if (*p == '\\') *p = '/';
                ++p;
            }
            size_t n = p - name;
            if (!n || n > 123) continue;
            for (unsigned j = 0; j < c->count; ++j) {
                const char *path = c->scripts[j].path;
                if (!strncmp(path, name, n) && !strcmp(path+n, ".gsc")) {
                    Expose(c->scripts + j, i+1, 1);
                    break;
                }
            }
        }
        Scan(c, file, i+1);
    }
    const char *names[IMPORTS];
    unsigned count = 0;
    for (unsigned i = 0; i < BUCKETS; ++i)
        for (Symbol *s = c->table[i]; s; s = s->next)
            if (s->exported && !s->external) {
                if (count == IMPORTS) return 0;
                names[count++] = s->name;
            }
    qsort(names, count, sizeof(*names), Compare);
    for (unsigned i = 0; i < count; ++i) SpFormat(out, "symbol %s\n", names[i]);
    return !out->failed;
}

static int Add(Catalogue *c, const char *path, const unsigned char *data, size_t size)
{
    if (!data || c->count == FILES || strlen(path) > 127 || size > 4*SP_MIB ||
        (c->total += size) > 32*SP_MIB || memchr(data, 0, size)) return 0;
    Script *file = c->scripts + c->count++;
    file->path = path;
    file->code = malloc(size + 1);
    if (!file->code) return 0;
    memcpy(file->code, data, size);
    file->code[size] = 0;
    Strip(file->code);
    SpFormat(&c->files, "file %s %u\n", path, (unsigned)size);
    SpBytes(&c->files, data, size);
    return !c->files.failed && Scan(c, file, 0);
}

static int Load(Catalogue *c, const SpStock *stock, const unsigned char *fight, size_t size)
{
    const char *extra = "campaign/fight.gsc";
    int added = 0;
    for (unsigned pack = 0; pack < stock->numbered; ++pack) {
        for (unsigned i = 0; i < stock->count; ++i) {
            const SpMember *m = stock->members + i;
            const char *name = m->key;
            if (m->pack != pack || strstr(name, "/mp/")) continue;
            const char *end = strchr(name, '.');
            if (!end || end == name || strcmp(end, ".gsc") ||
                strspn(name, "abcdefghijklmnopqrstuvwxyz0123456789_/-") != (size_t)(end-name)) continue;
            if (!strcmp(name, extra)) {
                if (!Add(c, extra, fight, size)) return 0;
                added = 1;
            } else {
                unsigned char *bytes = SpReadMember(m, 4*SP_MIB);
                int ok = Add(c, name, bytes, m->size);
                free(bytes);
                if (!ok) return 0;
            }
        }
    }
    return added || Add(c, extra, fight, size);
}

static int Fields(SpBuffer *out, const SpStock *stock)
{
    const SpMember *m = SpFindMember(stock, "radiant/keys.txt");
    if (!m) return 1;
    char *text = (char *)SpReadMember(m, SP_MIB);
    if (!text) return 0;
    Strip(text);
    for (char *p = text; *p;) {
        char *kind = Skip(p), *end = kind;
        while (Word(*end)) ++end;
        int n = (int)(end-kind);
        if (isspace((unsigned char)*end) &&
            ((n == 3 && !strncmp(kind, "int", 3)) || (n == 5 && !strncmp(kind, "float", 5)) ||
             (n == 6 && (!strncmp(kind, "string", 6) || !strncmp(kind, "vector", 6))))) {
            char *key = Skip(end);
            end = key;
            while (Word(*end)) ++end;
            if (end != key) SpFormat(out, "field %.*s %.*s\n", n, kind, (int)(end-key), key);
        }
        p = strchr(end, '\n');
        if (!p) break;
        ++p;
    }
    free(text);
    return !out->failed;
}

int SpCatalogue(SpBuffer *out, const SpStock *stock, const unsigned char *fight, size_t size)
{
    Catalogue *c = calloc(1, sizeof(*c));
    if (!c) return 0;
    int ok = Load(c, stock, fight, size) && SpShock(out, stock) && SpSight(out, stock) &&
        SpRumble(out, stock) && SpSounds(out, stock) && SpEquipment(out, stock) &&
        SpModels(out, stock) && Fields(out, stock) && Imports(out, c);
    if (ok) {
        SpBytes(out, c->files.data, c->files.size);
        SpBytes(out, "end\n", 4);
    }
    for (unsigned i = 0; i < c->count; ++i) {
        free(c->scripts[i].code);
        free(c->scripts[i].definitions);
    }
    for (unsigned i = 0; i < BUCKETS; ++i)
        while (c->table[i]) {
            Symbol *item = c->table[i];
            c->table[i] = item->next;
            free(item);
        }
    SpClear(&c->files);
    free(c);
    return ok && !out->failed;
}
