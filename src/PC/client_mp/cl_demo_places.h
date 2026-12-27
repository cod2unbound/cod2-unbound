#ifndef CL_DEMO_PLACES_H
#define CL_DEMO_PLACES_H

/* Places of a recording to jump back to: copies of one large state, each kept as its difference from the first.
 * They lie at least `spacing` apart. When they no longer fit, every other one goes and the spacing doubles, so a
 * long recording stays covered from its start to its end. Knows nothing of the game; times only have to grow with
 * the recording. */

typedef struct {
    int time;
    int bytes;           /* of data */
    int difference;      /* of those the difference, a list of { words equal, words that follow, the words } */
    unsigned char *data; /* the difference, then what goes with it */
} demoKept_t;

enum { DEMO_MOST_PLACES = 512 };

typedef struct {
    int spacing;  /* smallest distance in time */
    int limit;    /* bytes, all places together */
    int bytes, count;
    demoKept_t kept[DEMO_MOST_PLACES]; /* in the order of time */
} demoPlaces_t;

/* 1: a place at this time would be far enough from every other one. */
int DemoPlaces_Wanted(const demoPlaces_t *places, int time);
/* `state` and `first` are `size` bytes, a multiple of four, on a four byte boundary; `with` is anything else that
 * belongs to the place. 0: not kept, because it does not fit or there is no memory. */
int DemoPlaces_Keep(demoPlaces_t *places, int time, const void *state, const void *first, int size,
                    const void *with, int withBytes);
/* The last place at or before this time; NULL: none. */
const demoKept_t *DemoPlaces_Find(const demoPlaces_t *places, int time);
/* Writes the whole state. What was kept with it lies behind the difference. */
void DemoPlaces_Read(const demoKept_t *place, void *state, const void *first, int size);
void DemoPlaces_Clear(demoPlaces_t *places); /* spacing and limit stay */

#endif
