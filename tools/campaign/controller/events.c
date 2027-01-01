/* Screen shock and controller vibration. Treat references as archive
   keys, and accept only the two curves named by a known definition. */
#include "records.h"
#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int Compare(const void *a, const void *b)
{
    const SpMember *const *left = a, *const *right = b;
    return strcmp((*left)->key, (*right)->key);
}

static int Shock(SpBuffer *out, const char *name, char *data)
{
    static const char *fields[] = {"screenblendtime", "screenblendfadetime", "viewkickperiod",
        "viewkickradius", "viewkickfadetime", "sound", "soundfadeintime", "soundfadeouttime",
        "sounddrylevel", "soundwetlevel", "mouse", "mouse_sensitivityscale", "mouse_fadetime"};
    enum { COUNT = sizeof(fields)/sizeof(fields[0]) };
    double values[COUNT] = {0};
    const char *room = "generic";
    for (char *p = data; *p;) {
        char *line = p;
        p += strcspn(p, "\r\n");
        if (*p) *p++ = 0;
        while (isspace((unsigned char)*line)) ++line;
        char *quote = strchr(line, '"');
        if (!quote || quote == line || !isspace((unsigned char)quote[-1])) continue;
        char *value = quote+1, *end = strchr(value, '"');
        if (!end) continue;
        *end = 0;
        while (quote != line && isspace((unsigned char)quote[-1])) --quote;
        *quote = 0;
        SpLower(line);
        if (strncmp(line, "cg_shock_", 9)) continue;
        line += 9;
        if (!strcmp(line, "soundroomtype")) room = value;
        for (int i = 0; i < COUNT; ++i) {
            if (strcmp(fields[i], line)) continue;
            values[i] = strtod(value, &end);
            if (end == value || *end || !isfinite(values[i])) return 0;
        }
    }
    if (!SpTokenValid(room, 63, "")) return 0;
    SpFormat(out, "shock %s %s", name, room);
    for (int i = 0; i < COUNT; ++i) SpFormat(out, " %.8g", values[i]);
    SpBytes(out, "\n", 1);
    return !out->failed;
}

int SpShock(SpBuffer *out, const SpStock *stock)
{
    const SpMember *items[1024];
    unsigned count = 0;
    for (unsigned i = 0; i < stock->count; ++i) {
        const SpMember *m = stock->members+i;
        const char *key = m->key;
        if (strncmp(key, "shock/", 6)) continue;
        size_t n = strspn(key+6, "abcdefghijklmnopqrstuvwxyz0123456789_");
        if (!n || n > 63 || strcmp(key+6+n, ".shock")) continue;
        if (count == 1024) return 0;
        items[count++] = m;
    }
    qsort(items, count, sizeof(*items), Compare);
    for (unsigned i = 0; i < count; ++i) {
        char name[64];
        size_t n = strlen(items[i]->key) - 12;
        memcpy(name, items[i]->key + 6, n);
        name[n] = 0;
        char *data = (char *)SpReadMember(items[i], 65536);
        int ok = data && Shock(out, name, data);
        free(data);
        if (!ok) return 0;
    }
    return 1;
}

static int Graph(SpBuffer *out, char *p)
{
    int used = 0;
    unsigned count;
    if (sscanf(p, " RUMBLEGRAPHFILE %u%n", &count, &used) != 1 || !used || count > 1024) return 0;
    p += used;
    SpFormat(out, "%u\n", count);
    for (unsigned i = 0; i < count; ++i) {
        double x, y;
        used = 0;
        if (sscanf(p, " %lf %lf%n", &x, &y, &used) != 2 || !used || !isfinite(x) || !isfinite(y)) return 0;
        SpFormat(out, "%.9g %.9g\n", x, y);
        p += used;
    }
    while (isspace((unsigned char)*p)) ++p;
    return !*p && !out->failed;
}

static int Rumble(SpBuffer *out, const SpStock *stock, const char *name, char *data)
{
    if (strncmp(data, "RUMBLE\\", 7)) return 0;
    static const char *keys[] = {"duration", "effectiveDistance", "noDistanceFallOff", "lowRumbleFile", "highRumbleFile"};
    char *args[5] = {0};
    for (char *key = data+7; key;) {
        char *value = strchr(key, '\\');
        if (!value) return 0;
        *value++ = 0;
        char *next = strchr(value, '\\');
        if (next) *next++ = 0;
        for (int i = 0; i < 5; ++i)
            if (!strcmp(key, keys[i])) args[i] = value;
        key = next;
    }
    for (int i = 0; i < 5; ++i) if (!args[i] || !*args[i]) return 0;
    char *end;
    double duration = strtod(args[0], &end)*1000;
    if (*end || !isfinite(duration)) return 0;
    double distance = strtod(args[1], &end);
    if (*end || !isfinite(distance)) return 0;
    long local = strtol(args[2], &end, 10);
    if (*end || (local != 0 && local != 1)) return 0;
    SpFormat(out, "rumble %s %g %g %ld\n", name, duration, distance, local);
    for (int i = 3; i < 5; ++i) {
        SpLower(args[i]);
        size_t n = strspn(args[i], "abcdefghijklmnopqrstuvwxyz0123456789_");
        char key[1024];
        if (!n || n > 1012 || strcmp(args[i]+n, ".rmb")) return 0;
        snprintf(key, sizeof(key), "rumble/%s", args[i]);
        char *curve = (char *)SpReadMember(SpFindMember(stock, key), 4096);
        int ok = curve && Graph(out, curve);
        free(curve);
        if (!ok) return 0;
    }
    return 1;
}

int SpRumble(SpBuffer *out, const SpStock *stock)
{
    static const char *keys[] = {"rumble/damage_light", "rumble/damage_heavy",
        "rumble/tank_rumble", "rumble/artillery_quake"};
    for (int i = 0; i < 4; ++i) {
        const SpMember *m = SpFindMember(stock, keys[i]);
        if (!m) continue;
        char *data = (char *)SpReadMember(m, 4096);
        int ok = data && Rumble(out, stock, keys[i]+7, data);
        free(data);
        if (!ok) return 0;
    }
    return 1;
}
