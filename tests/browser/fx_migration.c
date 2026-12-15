/* Compile with FxChannel.c, FxCurve_load_obj.c and FxTemplate.c. */
#include "common_types.h"
#include <assert.h>
#include <math.h>
#include <stdlib.h>

extern void FxChannel_CreateViaMigration(const FxChannelBackwardCompatible *, int, float, int, FxChannel *);

void *Hunk_AllocAlignInternal(int size, int align)
{
    assert(align == 4);
    return malloc(size);
}

float flrand(float min, float max)
{
    (void)min;
    (void)max;
    abort();
}

static void check_linear(float start, float spread, float end, int unit)
{
    FxChannelBackwardCompatible source = {0};
    FxChannel result = {0};
    source.flags = 1;
    source.start[0] = (FxRange){start - spread, start + spread};
    source.end[0] = (FxRange){end, end};
    FxChannel_CreateViaMigration(&source, 1, 1000, unit, &result);
    const FxCurve *curve = result.curve;
    assert(curve && curve->dimensionCount == 1 && curve->keyCount == 2);
    float center = (result.scaleRange.mMin + result.scaleRange.mMax) * 0.5f;
    assert(fabsf(result.scaleRange.mMax - center - spread) < 0.00001f);
    assert(fabsf(curve->keys[1] * center - start) < 0.00001f);
    assert(fabsf(curve->keys[3] * center - end) < 0.00001f);
    if (unit)
        assert(center == 1);
    free((void *)curve);
}

int main(void)
{
    check_linear(12, 3, 36, 0);
    check_linear(36, 0, 12, 0);
    check_linear(6, 0, 6, 0);
    check_linear(0.25f, 0, 0.5f, 0);
    check_linear(1, 0, 0, 1);
    puts("PASS legacy effect channel scale and linear endpoints");
    return 0;
}
