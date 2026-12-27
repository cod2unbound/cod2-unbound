/* See cl_demo_places.h. */
#include "common_types.h"
#if COD2_RECONCILED && !defined(DEDICATED)
#include "cl_demo_places.h"

#include <limits.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

enum {
    BLOCK = 16,  /* words compared at once */
    APART = 3    /* equal words that end a run: a new run costs two */
};

static int DemoPlaces_Equal(const uint32_t *a, const uint32_t *b, int from, int words)
{
    while (from + BLOCK <= words && memcmp(a + from, b + from, BLOCK * sizeof(*a)) == 0)
        from += BLOCK;
    while (from < words && a[from] == b[from])
        ++from;
    return from;
}

static int DemoPlaces_Different(const uint32_t *a, const uint32_t *b, int from, int words)
{
    int equal = 0;

    while (from < words) {
        equal = a[from] == b[from] ? equal + 1 : 0;
        ++from;
        if (equal == APART)
            break;
    }
    return from - equal;
}

/* Words the difference takes; written when there is somewhere to write to. */
static int DemoPlaces_Difference(const uint32_t *state, const uint32_t *first, int words, uint32_t *to)
{
    int at = 0, used = 0;

    while (at < words) {
        const int begin = DemoPlaces_Equal(state, first, at, words);
        const int end = DemoPlaces_Different(state, first, begin, words);
        if (begin == words)
            break;
        if (to) {
            to[used] = begin - at;
            to[used + 1] = end - begin;
            memcpy(to + used + 2, state + begin, (end - begin) * sizeof(*to));
        }
        used += 2 + end - begin;
        at = end;
    }
    return used;
}

/* Every other one goes, the first of all last. */
static void DemoPlaces_Thin(demoPlaces_t *places)
{
    int left = 0;

    for (int i = 0; i < places->count; ++i) {
        if (i & 1 || places->count == 1) {
            places->bytes -= places->kept[i].bytes;
            free(places->kept[i].data);
        } else {
            places->kept[left++] = places->kept[i];
        }
    }
    places->count = left;
    if (places->spacing <= INT_MAX / 2)
        places->spacing *= 2;
}

/* The number of places at or before this time. */
static int DemoPlaces_Before(const demoPlaces_t *places, int time)
{
    int low = 0, high = places->count;

    while (low < high) {
        const int middle = (low + high) / 2;
        if (places->kept[middle].time <= time)
            low = middle + 1;
        else
            high = middle;
    }
    return low;
}

int DemoPlaces_Wanted(const demoPlaces_t *places, int time)
{
    const int before = DemoPlaces_Before(places, time);

    return (!before || (int64_t)time - places->kept[before - 1].time >= places->spacing) &&
           (before == places->count || (int64_t)places->kept[before].time - time >= places->spacing);
}

int DemoPlaces_Keep(demoPlaces_t *places, int time, const void *state, const void *first, int size,
                    const void *with, int withBytes)
{
    const int words = size / 4, difference = DemoPlaces_Difference(state, first, words, NULL) * 4;
    demoKept_t place = { .time = time, .bytes = difference + withBytes, .difference = difference };
    int before;

    if (place.bytes > places->limit)
        return 0;
    while (places->count == DEMO_MOST_PLACES || places->bytes > places->limit - place.bytes)
        DemoPlaces_Thin(places);
    if (!DemoPlaces_Wanted(places, time)) /* after thinning they lie further apart */
        return 0;
    place.data = malloc(place.bytes ? place.bytes : 1);
    if (!place.data)
        return 0;
    DemoPlaces_Difference(state, first, words, (uint32_t *)place.data);
    if (withBytes)
        memcpy(place.data + difference, with, withBytes);

    before = DemoPlaces_Before(places, time);
    memmove(&places->kept[before + 1], &places->kept[before], (places->count - before) * sizeof(place));
    places->kept[before] = place;
    places->bytes += place.bytes;
    ++places->count;
    return 1;
}

const demoKept_t *DemoPlaces_Find(const demoPlaces_t *places, int time)
{
    const int before = DemoPlaces_Before(places, time);
    return before ? &places->kept[before - 1] : NULL;
}

void DemoPlaces_Read(const demoKept_t *place, void *state, const void *first, int size)
{
    const uint32_t *from = (const uint32_t *)place->data, *const end = from + place->difference / 4;
    uint32_t *to = state;

    memcpy(state, first, size);
    while (from < end) {
        to += from[0];
        memcpy(to, from + 2, from[1] * sizeof(*to));
        to += from[1];
        from += 2 + from[1];
    }
}

void DemoPlaces_Clear(demoPlaces_t *places)
{
    for (int i = 0; i < places->count; ++i)
        free(places->kept[i].data);
    places->count = places->bytes = 0;
}
#endif
