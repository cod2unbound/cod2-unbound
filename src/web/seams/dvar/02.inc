/* Included by src/PC/universal/dvar.c in the browser build (COD2_HOSTED).
 * A shared profile can contain more settings than this edition has slots.
 * Keep unregistered archive lines in file order. A later registration or
 * lookup (including vstr) claims the saved string by name, just as if the
 * player had set it before registration. Never execute a retained line. */
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>

typedef struct deferredSetting_s {
    struct deferredSetting_s *next, *bucket;
    size_t nameLength, valueLength;
    char line[];
} deferredSetting_t;

static deferredSetting_t *deferredSettings, *deferredBuckets[256];
static int deferredCount;

static void Dvar_ClearDeferred(void)
{
    while (deferredSettings) {
        deferredSetting_t *next = deferredSettings->next;
        free(deferredSettings);
        deferredSettings = next;
    }
    memset(deferredBuckets, 0, sizeof(deferredBuckets));
    deferredCount = 0;
}

static const dvar_t *Dvar_ClaimDeferred(const char *name)
{
    if (!deferredCount || !*name) return NULL;
    deferredSetting_t *item = deferredBuckets[Dvar_GenerateHashValue(name)];
    size_t n = strlen(name);
    const dvar_t *result = NULL;
    for (; item; item = item->bucket) {
        if (item->nameLength != n || strncasecmp(name, item->line + 5, n)) continue;
        item->nameLength = 0;
        --deferredCount;
        /* Buckets are newest first. Only the last assignment takes effect. */
        if (!result) {
            char *value = item->line + 5 + n + 2;
            value[item->valueLength] = 0;
            result = Dvar_RegisterString(name, value, DVAR_FLAG_EXTERNAL | 1);
        }
    }
    return result;
}

void Dvar_WriteDeferred(FILE *file)
{
    for (deferredSetting_t *item = deferredSettings; item; item = item->next)
        if (item->nameLength) fputs(item->line, file);
}

void Dvar_ReportDeferred(void)
{
    if (deferredCount)
        Com_Printf("Left %d settings aside for the other edition. They are still in your profile.\n", deferredCount);
}

/* Accept only the writer's single quoted seta command. Keep binds, scripts
 * and already registered settings on the usual command path. */
static deferredSetting_t *Dvar_DeferLine(char *line, char *end, char *next)
{
    if (end - line < 9 || strncasecmp(line, "seta ", 5))
        return NULL;
    char *name = line + 5;
    size_t n = strspn(name, "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_");
    if (!n || (size_t)(end - name) <= n + 2 || name[n] != ' ' || name[n + 1] != '"' ||
        memchr(name + n + 2, '"', end - (name + n + 2)) != end - 1)
        return NULL;

    name[n] = 0;
    unsigned hash = Dvar_GenerateHashValue(name);
    dvar_t *known = dvarHashTable[hash];
    while (known && I_stricmp(known->name, name))
        known = (dvar_t *)(uintptr_t)known->hashNext;
    int skip = known || Dvar_IsPlayerKeyField(name);
    name[n] = ' ';
    if (skip)
        return NULL;

    size_t length = next - line;
    deferredSetting_t *item = malloc(sizeof(*item) + length + 1);
    if (!item) {
        Com_Error(0, "Not enough memory to keep the profile settings");
        return NULL;
    }
    item->next = NULL;
    item->bucket = deferredBuckets[hash];
    deferredBuckets[hash] = item;
    item->nameLength = n;
    item->valueLength = end - name - n - 3;
    memcpy(item->line, line, length);
    item->line[length] = 0;
    ++deferredCount;
    return item;
}

void Dvar_DeferProfile(char *text)
{
    Dvar_ClearDeferred();
    deferredSetting_t **tail = &deferredSettings;
    char *out = text;
    for (char *line = text; line && *line;) {
        char *end = line + strcspn(line, "\r\n");
        char *next = end + strspn(end, "\r\n");
        deferredSetting_t *item = Dvar_DeferLine(line, end, next);
        if (item) {
            *tail = item;
            tail = &item->next;
        } else {
            memmove(out, line, next - line);
            out += next - line;
        }
        line = next;
    }
    if (out) *out = 0;
}
