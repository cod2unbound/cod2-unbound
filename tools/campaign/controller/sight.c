/* Sample the two curves that block sight. Runner references expand only
   one level, even when effects point back to each other. */
#include "records.h"
#include <ctype.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    char name[121];
    double delay, life, radius[17], opacity[17];
} Particle;
typedef struct { char parent[121], child[121]; double delay; } Runner;
typedef struct { Particle *groups; Runner *runners; unsigned count, links; } Effects;

static char *Skip(char *p)
{
    while (isspace((unsigned char)*p)) ++p;
    return p;
}

static int Word(char c) { return isalnum((unsigned char)c) || c == '_'; }
static char *Field(char *start, const char *key)
{
    size_t n = strlen(key);
    for (char *p = start; (p = strstr(p, key)); p += n)
        if ((p == start || !Word(p[-1])) && !Word(p[n])) return p + n;
    return NULL;
}

static double Scalar(char *p, const char *key, double fallback)
{
    size_t n = strlen(key);
    while (*p) {
        while (*p == ' ' || *p == '\t') ++p;
        if (!strncmp(p, key, n) && (p[n] == ' ' || p[n] == '\t')) {
            p += n;
            double sum = 0;
            unsigned count = 0;
            for (;;) {
                while (*p == ' ' || *p == '\t') ++p;
                if (!*p || *p == '\r' || *p == '\n') break;
                char *end;
                double v = strtod(p, &end);
                if (end == p || !isfinite(v)) return NAN;
                sum += v;
                ++count;
                p = end;
            }
            return count ? sum/count : fallback;
        }
        p += strcspn(p, "\n");
        if (*p) ++p;
    }
    return fallback;
}

static int Curve(char *block, const char *key, double *samples)
{
    char *open = block;
    while ((open = Field(open, key)) && *Skip(open) != '{') {}
    if (!open) return 0;
    open = Skip(open) + 1;
    char *close = strchr(open, '}');
    if (!close) return 0;
    *close = 0;
    double scale = Scalar(open, "scale", 1);
    char *p = Field(open, "curve");
    *close = '}';
    if (!p || *Skip(p) != '[' || !isfinite(scale)) return 0;
    p = Skip(p) + 1;
    char *end = strchr(p, ']');
    if (!end || end >= close) return 0;
    int sample = 0, first = 1;
    double a = 0, v = 0;
    while ((p = Skip(p)) < end) {
        char *next;
        double b = strtod(p, &next);
        if (next == p || !isfinite(b)) return 0;
        p = next;
        double w = strtod(p, &next)*scale;
        if (next == p || !isfinite(w)) return 0;
        p = next;
        if (first) {
            if (b != 0) return 0;
            first = 0;
        } else {
            if (b <= a) continue;
            while (sample <= 16 && sample/16. <= b) {
                samples[sample] = v + (w-v)*(sample/16.-a)/(b-a);
                ++sample;
            }
        }
        if (b == 1) return sample == 17;
        a = b;
        v = w;
    }
    return 0;
}

static int Children(Effects *effects, const char *name, char *block, double delay)
{
    for (char *p = block; (p = Field(p, "playfx"));) {
        if (*Skip(p) != '[') continue;
        p = Skip(p) + 1;
        char *end = strchr(p, ']');
        if (!end) break;
        while ((p = Skip(p)) < end) {
            char *line = p;
            while (p < end && *p != '\n') ++p;
            if (*line == '/') ++line;
            if (strncmp(line, "fx/", 3)) continue;
            line += 3;
            size_t n = strspn(line, "abcdefghijklmnopqrstuvwxyz0123456789_/-");
            if (!n || n > 120) continue;
            char *tail = line + n;
            if (!strncmp(tail, ".efx", 4)) tail += 4;
            if (Skip(tail) < p) continue;
            if (effects->links == 16384) return 0;
            Runner *r = effects->runners + effects->links++;
            strcpy(r->parent, name);
            memcpy(r->child, line, n);
            r->child[n] = 0;
            r->delay = delay;
        }
        p = end+1;
    }
    return 1;
}

static int Effect(Effects *effects, const char *name, char *data)
{
    SpLower(data);
    for (char *p = data; *p;) {
        int particle = !strncmp(p, "particle", 8);
        if ((particle || !strncmp(p, "fxrunner", 8)) && *Skip(p+8) == '{') {
            char *body = Skip(p+8)+1, *end = strstr(body, "\n}");
            if (!end) break;
            *end = 0;
            double delay = Scalar(body, "delay", 0);
            if (!isfinite(delay)) return 0;
            if (!particle) {
                if (!Children(effects, name, body, delay)) return 0;
            } else if (Field(body, "blockssight")) {
                if (effects->count == 1024) return 0;
                Particle *group = effects->groups + effects->count++;
                strcpy(group->name, name);
                group->delay = delay;
                group->life = Scalar(body, "life", 0);
                if (!isfinite(group->life) || !Curve(body, "size", group->radius) ||
                    !Curve(body, "alpha", group->opacity)) return 0;
            }
            p = end+2;
        }
        p += strcspn(p, "\n");
        if (*p) ++p;
    }
    return 1;
}

static void Emit(SpBuffer *out, const Particle *group, const char *name, double delay)
{
    SpFormat(out, "sight %s %g %g\n", name, delay + group->delay, group->life);
    for (int i = 0; i < 17; ++i)
        SpFormat(out, "%.8g %.8g\n", group->radius[i], group->opacity[i]);
}

int SpSight(SpBuffer *out, const SpStock *stock)
{
    Effects fx = {calloc(1024, sizeof(Particle)), calloc(16384, sizeof(Runner)), 0, 0};
    int ok = fx.groups && fx.runners;
    for (unsigned pack = 0; ok && pack < stock->numbered; ++pack) {
        for (unsigned i = 0; ok && i < stock->count; ++i) {
            const SpMember *m = stock->members+i;
            if (m->pack != pack || strncmp(m->key, "fx/", 3)) continue;
            size_t n = strspn(m->key+3, "abcdefghijklmnopqrstuvwxyz0123456789_/-");
            if (!n || n > 120 || strcmp(m->key+3+n, ".efx")) continue;
            char name[121];
            memcpy(name, m->key+3, n);
            name[n] = 0;
            char *data = (char *)SpReadMember(m, SP_MIB);
            ok = data && Effect(&fx, name, data);
            free(data);
        }
    }
    for (unsigned i = 0; ok && i < fx.count; ++i)
        Emit(out, fx.groups+i, fx.groups[i].name, 0);
    for (unsigned i = 0; ok && i < fx.links; ++i)
        for (unsigned j = 0; j < fx.count; ++j)
            if (!strcmp(fx.runners[i].child, fx.groups[j].name))
                Emit(out, fx.groups+j, fx.runners[i].parent, fx.runners[i].delay);
    free(fx.groups);
    free(fx.runners);
    return ok && !out->failed;
}
