#ifndef COD2_MAP_PLAN_H
#define COD2_MAP_PLAN_H

/* A ground plan of a map, from the map's own file: the floors a player can reach, seen from above.
 *
 * The highest surface would show roofs. So the plan starts at the spawn points and walks: up a step or a jump, down a
 * drop, wherever there is room to stand, stopped by what stops a player. A cell of the plan keeps the lowest floor
 * reached there, and in a second picture the highest one, where two lie above each other. Its value is the kind of
 * ground the map names and the height. No texture is read, and nothing here is a colour.
 *
 * A map can come from a stranger. Every offset, count and index is checked before use, and every list, the grid, and
 * the time have a limit. A map that cannot be right gives no plan. */

#include <stdint.h>

enum {
    PLAN_MAX_FILE = 256 << 20,
    PLAN_MAX_SIDE = 4096,    /* cells along one side of the grid */
    PLAN_MAX_LAYERS = 64,    /* surfaces kept above one cell */
    PLAN_OUTSIDE = 0,        /* nothing a player could stand on */
    PLAN_WALL = 1,           /* the same, next to a floor that was reached */
    PLAN_FIRST = 2,          /* then PLAN_LEVELS values for each kind, low to high */
    PLAN_LEVELS = 31
};

typedef enum {
    PLAN_EARTH, PLAN_GRASS, PLAN_WOOD, PLAN_STONE, PLAN_SAND, PLAN_SNOW, PLAN_METAL, PLAN_WATER,
    PLAN_KINDS
} planKind_t;

typedef enum {
    PLAN_DONE,
    PLAN_DAMAGED,     /* the file ends too early, or something in it cannot be right */
    PLAN_OTHER,       /* not a map of this game's version */
    PLAN_NO_START,    /* no spawn point with a floor under it */
    PLAN_LIMIT,       /* larger than any of the limits, or no memory */
    PLAN_LATE
} planEnd_t;

typedef struct mapPlan_s {
    int width, height;        /* cells; the first row is the northern one */
    float left, top;          /* the outer corner of the first cell, in the game's units */
    float unit;               /* the side of a cell */
    float low, high;          /* the heights of the first and the last level */
    int upstairs;             /* some cell has a second floor */
    unsigned char *ground;    /* width * height values */
    unsigned char *upper;     /* the same with the higher floor; PLAN_OUTSIDE where there is only one */
} mapPlan_t;

/* The next bytes of the map file, as fread gives them: fewer than asked for only at its end. */
typedef int (*planRead_t)(void *context, void *buffer, int length);
/* Asked now and then while it works: whether to give up. */
typedef int (*planLate_t)(void);

planEnd_t MapPlan_Make(mapPlan_t *plan, planRead_t read, void *context, planLate_t late);
void MapPlan_Free(mapPlan_t *plan);

#endif
