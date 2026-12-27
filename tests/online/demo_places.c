/* The store of places in cl_demo_places.c: what comes out is what went in, wherever the differences lie, the room
 * is never passed, and what is thinned out still covers the recording from its start to its end. */
#undef NDEBUG
#include "PC/client_mp/cl_demo_places.c"
#include <assert.h>
#include <stdio.h>

enum { WORDS = 5000, SIZE = WORDS * 4 };
static unsigned int first[WORDS], state[WORDS], out[WORDS], random_state = 5;
static demoPlaces_t places;

static unsigned int number_below(unsigned int below)
{
    random_state = random_state * 1103515245u + 12345u;
    return (random_state >> 8) % below;
}

/* The state at a time can be made again. */
static void make(int time)
{
    random_state = (unsigned int)time;
    memcpy(state, first, SIZE);
    for (int runs = (int)number_below(60); runs--;) {
        const int from = (int)number_below(WORDS), length = 1 + (int)number_below(40), apart = 1 + (int)number_below(5);
        for (int i = from; i < from + length && i < WORDS; i += apart)
            state[i] = number_below(1000000);
    }
    if (time % 3 == 0)
        state[0] = ~first[0];
    if (time % 5 == 0)
        state[WORDS - 1] = ~first[WORDS - 1];
}

static void check_one(const demoKept_t *kept)
{
    char with[32];

    memset(out, 0xee, SIZE);
    DemoPlaces_Read(kept, out, first, SIZE);
    make(kept->time);
    assert(!memcmp(out, state, SIZE));
    snprintf(with, sizeof(with), "with %d", kept->time);
    assert(!strcmp((const char *)kept->data + kept->difference, with));
    assert(kept->bytes == kept->difference + (int)strlen(with) + 1);
}

static int keep(int time)
{
    char with[32];

    make(time);
    snprintf(with, sizeof(with), "with %d", time);
    return DemoPlaces_Keep(&places, time, state, first, SIZE, with, (int)strlen(with) + 1);
}

static void check_all(void)
{
    int bytes = 0;

    for (int i = 0; i < places.count; ++i) {
        check_one(&places.kept[i]);
        bytes += places.kept[i].bytes;
        assert(!i || places.kept[i].time - places.kept[i - 1].time >= places.spacing);
        assert(DemoPlaces_Find(&places, places.kept[i].time) == &places.kept[i]);
        assert(DemoPlaces_Find(&places, places.kept[i].time - 1) == (i ? &places.kept[i - 1] : NULL));
    }
    assert(bytes == places.bytes && bytes <= places.limit && places.count <= DEMO_MOST_PLACES);
}

int main(void)
{
    for (int i = 0; i < WORDS; ++i)
        first[i] = number_below(1000000);

    /* Out of order, as jumps come, and never two too near each other. */
    places = (demoPlaces_t){ .spacing = 100, .limit = 100 << 20 };
    assert(!DemoPlaces_Find(&places, INT_MAX));
    for (int i = 0; i < 3000; ++i) {
        const int time = (int)number_below(20000), wanted = DemoPlaces_Wanted(&places, time);
        const unsigned int here = random_state;
        assert(keep(time) == wanted);
        random_state = here + (unsigned int)i;
    }
    assert(places.count > 100 && places.spacing == 100);
    check_all();
    DemoPlaces_Clear(&places);
    assert(!places.count && !places.bytes && places.spacing == 100);

    /* More than fit: further apart, from the first to the last. */
    places.limit = 60000;
    for (int time = 0; time < 100000; time += 50)
        keep(time);
    check_all();
    assert(places.spacing > 100 && places.count > 2 && places.kept[0].time < 200);
    assert(100000 - places.kept[places.count - 1].time <= 2 * places.spacing);
    DemoPlaces_Clear(&places);

    /* More than are counted, though they fit. */
    places = (demoPlaces_t){ .spacing = 1, .limit = 100 << 20 };
    for (int time = 0; time < 2000; ++time)
        keep(time);
    check_all();
    assert(places.spacing > 1);
    DemoPlaces_Clear(&places);

    /* No room at all; and a state like the first, which takes none. */
    places = (demoPlaces_t){ .spacing = 1, .limit = 8 };
    assert(!keep(15) && !places.count);
    assert(DemoPlaces_Keep(&places, 7, first, first, SIZE, NULL, 0) && !places.bytes);
    DemoPlaces_Read(&places.kept[0], out, first, SIZE);
    assert(!memcmp(out, first, SIZE));
    DemoPlaces_Clear(&places);

    puts("places of a recording: ok");
    return 0;
}
