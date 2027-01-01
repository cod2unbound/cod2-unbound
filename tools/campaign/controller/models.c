/* Read bounded metadata from the versioned binary model and animation
   records. Pose channels are skipped unless the client needs a camera. */
#include "records.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct { unsigned char *p, *end; } Reader;
typedef struct { unsigned count, width; unsigned char *indices, *values; } Channel;
typedef struct { double v[4]; } Key;

static unsigned Short(const unsigned char *p) { return p[0] | p[1] << 8; }
static double Real(const unsigned char *p)
{
    uint32_t bits = SpWord(p);
    float value;
    memcpy(&value, &bits, sizeof(value));
    return value;
}

static unsigned char *Take(Reader *r, size_t n)
{
    if (n > (size_t)(r->end - r->p)) return NULL;
    unsigned char *p = r->p;
    r->p += n;
    return p;
}

static char *String(Reader *r)
{
    unsigned char *p = r->p, *end = memchr(p, 0, r->end-p);
    if (!end) return NULL;
    r->p = end + 1;
    return (char *)p;
}

static int ReadChannel(Reader *r, Channel *c, unsigned frames, unsigned stride)
{
    unsigned char *p = Take(r, 2);
    if (!p) return 0;
    c->count = Short(p);
    c->width = c->count > 1 && c->count < frames ? (frames <= 256 ? 1 : 2) : 0;
    c->indices = Take(r, c->count * c->width);
    c->values = Take(r, c->count * stride);
    return c->indices && c->values;
}

static unsigned Index(const Channel *c, unsigned i)
{
    if (!c->width) return i;
    return c->width == 1 ? c->indices[i] : Short(c->indices + 2*i);
}

static double Fourth(double x, double y, double z)
{
    return sqrt(fmax(0, 32767.*32767. - x*x - y*y - z*z));
}

static int Expand(const Channel *c, unsigned frames, unsigned stride, Key *out)
{
    if (c->count > frames) return 0;
    if (!c->count) {
        if (stride != 12)
            for (unsigned i = 0; i < frames; ++i) out[i].v[3] = 1;
        return 1;
    }
    unsigned a = 0;
    Key prev = {{0}};
    for (unsigned i = 0; i < c->count; ++i) {
        unsigned b = Index(c, i);
        if ((!i && b) || (i && b <= a) || b >= frames) return 0;
        const unsigned char *p = c->values + i*stride;
        Key next = {{0}};
        if (stride == 12) {
            for (int j = 0; j < 3; ++j) next.v[j] = Real(p + 4*j);
        } else {
            if (stride == 2) next.v[2] = (int16_t)Short(p);
            else for (int j = 0; j < 3; ++j) next.v[j] = (int16_t)Short(p + 2*j);
            next.v[3] = Fourth(next.v[0], next.v[1], next.v[2]);
            double dot = 0;
            for (int j = 0; j < 4; ++j) dot += next.v[j]*prev.v[j];
            if (dot < 0)
                for (int j = 0; j < 4; ++j) next.v[j] = -next.v[j];
        }
        for (unsigned t = a; t < b; ++t)
            for (int j = 0; j < 4; ++j)
                out[t].v[j] = prev.v[j] + (next.v[j]-prev.v[j])*(t-a)/(b-a);
        prev = next;
        a = b;
    }
    if (c->count > 1 && a != frames-1) return 0;
    while (a < frames) out[a++] = prev;
    return 1;
}

static double Length(const double *v)
{
    double sum = 0;
    for (int i = 0; i < 4; ++i) sum += v[i]*v[i];
    return sqrt(sum);
}

static int Camera(SpBuffer *out, unsigned frames, const Channel *tracks, unsigned simple)
{
    if (!frames || frames > 4096) return 0;
    Key *q = calloc(3 * frames, sizeof(Key));
    if (!q) return 0;
    Key *position = q + frames, *feet = position + frames;
    int ok = Expand(tracks, frames, simple ? 2 : 6, q) &&
             Expand(tracks+1, frames, 12, position) && Expand(tracks+3, frames, 12, feet);
    if (ok) SpFormat(out, "camera %u\n", frames);
    for (unsigned i = 0; ok && i < frames; ++i) {
        double length = Length(q[i].v);
        if (!length) { ok = 0; break; }
        for (int j = 0; j < 4; ++j) SpFormat(out, "%.9g ", q[i].v[j] / length);
        for (int j = 0; j < 3; ++j) SpFormat(out, "%.9g ", position[i].v[j]);
        for (int j = 0; j < 3; ++j) SpFormat(out, "%.9g%c", feet[i].v[j], j == 2 ? '\n' : ' ');
    }
    free(q);
    return ok;
}

static int Clip(SpBuffer *out, const char *name, Reader r)
{
    unsigned char *header = Take(&r, 9);
    if (!header || Short(header) != 14 || !Short(header+2) || (int16_t)Short(header+7) <= 0) return 1;
    unsigned flags = header[6], bones = Short(header+4), frames = Short(header+2) + (flags & 1);
    if (bones > 128) return 0;
    SpFormat(out, "clip %s %u %u %u", name, frames-1, Short(header+7), flags & 1);
    if (flags & 2) {
        Channel rotation, position;
        if (!ReadChannel(&r, &rotation, frames, 2) || !ReadChannel(&r, &position, frames, 12)) return 0;
        for (int last = 0; last < 2; ++last) {
            int z = rotation.count ? (int16_t)Short(rotation.values + last*(rotation.count-1)*2) : 0;
            for (int i = 0; i < 3; ++i) {
                double v = position.count ? Real(position.values + last*(position.count-1)*12 + 4*i) : 0;
                SpFormat(out, " %.9g", v);
            }
            SpFormat(out, " %.9g", 2*asin(fmax(-1., z/32767.)) * (180./3.14159265358979323846));
        }
    } else SpFormat(out, " 0 0 0 0");
    SpBytes(out, "\n", 1);
    unsigned width = (bones + 7)/8;
    if (r.end-r.p > 16*SP_MIB || !Take(&r, width)) return 0;
    unsigned char *simple = Take(&r, width);
    if (!simple) return 0;
    char *names[128];
    for (unsigned i = 0; i < bones; ++i) {
        names[i] = String(&r);
        if (!names[i]) return 0;
        SpLower(names[i]);
    }
    Channel tracks[256];
    for (unsigned i = 0; i < bones; ++i) {
        int small = simple[i/8] & (1u << (i%8));
        if (!ReadChannel(&r, tracks+2*i, frames, small ? 2 : 6) ||
            !ReadChannel(&r, tracks+2*i+1, frames, 12)) return 0;
    }
    if ((bones == 2 || (bones == 3 && !strcmp(names[0], "tag_origin"))) &&
        !strcmp(names[bones-2], "tag_view_cam") && !strcmp(names[bones-1], "tag_guy_feet") &&
        !Camera(out, frames, tracks + 2*(bones-2), simple[0] & (1u << (bones-2)))) return 0;
    unsigned char *events = Take(&r, 1);
    if (!events || *events == 255) return 0;
    for (unsigned i = 0; i < *events; ++i) {
        char *note = String(&r);
        unsigned char *tick = Take(&r, 2);
        if (!note || strlen(note) > 255 || !tick || Short(tick) >= frames) return 0;
    }
    SpFormat(out, "notes %zu\n", (size_t)(r.p-events));
    SpBytes(out, events, r.p-events);
    return !out->failed;
}

static int BindPose(SpBuffer *out, const unsigned char *poses, unsigned roots, unsigned i)
{
    double result[4][3] = {{1,0,0},{0,1,0},{0,0,1},{0,0,0}};
    while (i >= roots) {
        const unsigned char *p = poses + (i-roots)*19;
        if (*p >= i) return 0;
        double q[4] = {(int16_t)Short(p+13), (int16_t)Short(p+15), (int16_t)Short(p+17), 0};
        q[3] = round(Fourth(q[0], q[1], q[2]));
        double length = Length(q);
        double x = q[0]/length, y = q[1]/length, z = q[2]/length, w = q[3]/length;
        double rows[3][3] = {
            {1-2*(y*y+z*z), 2*(x*y-z*w), 2*(x*z+y*w)},
            {2*(x*y+z*w), 1-2*(x*x+z*z), 2*(y*z-x*w)},
            {2*(x*z-y*w), 2*(y*z+x*w), 1-2*(x*x+y*y)}
        };
        for (int j = 0; j < 4; ++j) {
            double prev[3];
            memcpy(prev, result[j], sizeof(prev));
            for (int k = 0; k < 3; ++k) {
                /* Preserve the small residual when two nearly opposite
                   products cancel, as in the reference compensated sum. */
                double sum = 0, residual = 0;
                for (int axis = 0; axis < 3; ++axis) {
                    double term = rows[k][axis]*prev[axis], next = sum + term;
                    residual += fabs(sum) >= fabs(term) ? (sum-next)+term : (term-next)+sum;
                    sum = next;
                }
                result[j][k] = (sum + residual) + (j == 3 ? Real(p+1+4*k) : 0);
            }
        }
        i = *p;
    }
    for (unsigned j = 0; j < 4; ++j)
        for (unsigned k = 0; k < 3; ++k)
            SpFormat(out, " %.9g", result[j][k]);
    SpBytes(out, "\n", 1);
    return !out->failed;
}

static int Tags(SpBuffer *out, const char *name, Reader r)
{
    unsigned char *header = Take(&r, 6);
    if (!header || Short(header) != 20) return 1;
    unsigned children = Short(header+2), roots = Short(header+4);
    if (children + roots > 127) return 1;
    const unsigned char *poses = Take(&r, children*19);
    if (!poses) return 1;
    char *tags[127];
    for (unsigned i = 0; i < children + roots; ++i)
        if (!(tags[i] = String(&r))) return 1;
    for (unsigned i = 0; i < children + roots; ++i) {
        if (!SpTokenValid(tags[i], 127, ".-")) continue;
        SpLower(tags[i]);
        SpFormat(out, "tag %s %s", name, tags[i]);
        if (!BindPose(out, poses, roots, i)) return 0;
    }
    return 1;
}

static int Model(SpBuffer *out, const SpStock *stock, const SpMember *m)
{
    unsigned char *header = SpReadPrefix(m, 128);
    if (!header) return 0;
    int ok = 1;
    unsigned size = m->size < 128 ? m->size : 128;
    if (size > 31 && Short(header) == 20 && memchr(header+31, 0, size-31)) {
        char key[128];
        snprintf(key, sizeof(key), "xmodelparts/%s", (char *)header+31);
        SpLower(key);
        const SpMember *parts = SpFindMember(stock, key);
        if (parts && parts->size >= 6 && parts->size < SP_MIB) {
            unsigned char *data = SpReadMember(parts, SP_MIB);
            ok = data && Tags(out, m->key, (Reader){data, data + parts->size});
            free(data);
        }
    }
    free(header);
    return ok;
}

int SpModels(SpBuffer *out, const SpStock *stock)
{
    for (int pass = 0; pass < 2; ++pass) {
        for (unsigned pack = 0; pack < stock->numbered; ++pack) {
            for (unsigned i = 0; i < stock->count; ++i) {
                const SpMember *m = stock->members+i;
                if (m->pack != pack) continue;
                if (pass) {
                    if (!strncmp(m->key, "xmodel/", 7) && !Model(out, stock, m)) return 0;
                } else if (m->size >= 9 && !strncmp(m->key, "xanim/", 6) &&
                           SpTokenValid(m->key+6, 120, "-")) {
                    unsigned char *data = SpReadMember(m, 18*SP_MIB);
                    int ok = data && Clip(out, m->key+6, (Reader){data, data+m->size});
                    free(data);
                    if (!ok) return 0;
                }
            }
        }
    }
    return !out->failed;
}
