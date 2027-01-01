#ifndef WIN_COD2X_BENCHMARK147_H
#define WIN_COD2X_BENCHMARK147_H
#include <stdint.h>
#include <string.h>
#include <math.h>

typedef struct {
    unsigned bins[2001], count;
    uint64_t total, overflow;
} FrameSample147;
typedef struct { float rate, low, high, variation; } FrameScore147;
typedef struct { int timer, sleep, priority, cpu; float resolution; } FrameSetup147;
typedef struct {
    FrameSetup147 choices[72];
    FrameScore147 free[72], capped[72], sweep[18];
    float intervals[18];
    int count, limit, duration[3], intervalsCount;
} FramePlan147;

static void FrameAdd147(FrameSample147 *s, unsigned us)
{
    if (!us) return;
    unsigned bin = us/50;
    if (bin >= 2000) {
        bin = 2000;
        s->overflow += us;
    }
    ++s->bins[bin];
    ++s->count;
    s->total += us;
}

static float FrameRate147(const FrameSample147 *s, unsigned percentile)
{
    unsigned rank = s->count*percentile/100;
    for (unsigned i = 0; i < 2000; ++i) {
        if (rank < s->bins[i]) return 1000000.f/(i*50+25);
        rank -= s->bins[i];
    }
    return s->overflow ? 1000000.f*s->bins[2000]/s->overflow : 0;
}

static FrameScore147 FrameGrade147(const FrameSample147 *s, int cap)
{
    FrameScore147 score = {0};
    if (s->count >= 50) {
        score.rate = (float)(1000000.0*s->count/s->total);
        score.low = FrameRate147(s,99);
        score.high = FrameRate147(s,1);
        score.variation = score.high-score.low + 2*fabsf(score.rate-cap);
    }
    return score;
}

static int FrameSame147(FrameSetup147 a, FrameSetup147 b)
{
    return a.cpu == b.cpu && a.timer == b.timer && a.sleep == b.sleep &&
           a.priority == b.priority && fabsf(a.resolution-b.resolution) < .0001f;
}

static void FramePrepare147(FramePlan147 *p, FrameSetup147 original, int cap, unsigned available)
{
    memset(p,0,sizeof(*p));
    p->limit = cap >= 125 && cap <= 250 ? cap : 250;
    available |= 1;
    for (int i = 0; i < 72; ++i) {
        FrameSetup147 c = { i/12%2, i/24, i/4%3, i%4, original.resolution };
        if (available & (1u<<c.cpu))
            p->choices[p->count++] = c;
    }
    int block = 48000/p->count;
    int limited = 300 + 60000/(p->limit-60);
    p->duration[0] = block;
    p->duration[1] = block > limited ? block : limited;
    p->duration[2] = p->duration[1] > 1500 ? p->duration[1] : 1500;
    p->intervals[p->intervalsCount++] = original.resolution;
    for (int ms = 50; ms <= 100; ms += ms < 60 ? 1 : ms < 80 ? 5 : 10) {
        float value = ms*.01f;
        if (fabsf(value-original.resolution) > .0001f)
            p->intervals[p->intervalsCount++] = value;
    }
}

/* Require two usable samples. Use the uncapped run to break close ties in
   pacing, so a single unusual frame cannot decide the processor setting. */
static int FrameBest147(const FramePlan147 *p)
{
    float min = 0;
    int best = -1;
    for (int i = 0; i < p->count; ++i) {
        if (!p->free[i].rate || !p->capped[i].rate) continue;
        if (best < 0 || p->capped[i].variation < min) {
            min = p->capped[i].variation;
            best = i;
        }
    }
    if (best < 0) return -1;
    for (int i = 0; i < p->count; ++i)
        if (p->capped[i].rate && p->capped[i].variation <= min*1.25f+4 &&
            p->free[i].rate > p->free[best].rate)
            best = i;
    return best;
}

static int FrameInterval147(const FramePlan147 *p)
{
    int best = -1;
    for (int i = 0; i < p->intervalsCount; ++i)
        if (p->sweep[i].rate && (best < 0 || p->sweep[i].variation < p->sweep[best].variation))
            best = i;
    return best;
}
#endif
