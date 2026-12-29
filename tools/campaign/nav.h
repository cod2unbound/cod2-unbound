#ifndef CAMPAIGN_NAV_H
#define CAMPAIGN_NAV_H
#include "world.h"

enum { NAV_ALLY = 1, NAV_AXIS = 2, NAV_BOTH = 3 };
enum { NAV_STAND = 1, NAV_CROUCH = 2, NAV_PRONE = 4, NAV_ANY = 7 };
typedef struct {
    SpId id, owner;
    float pos[3];
    const char *type;
    unsigned first, count, flags;
    int teams, stance, cover, disabled;
} NavNode;
typedef struct {
    unsigned to;
    float cost;
    int blocked, collision;
} NavLink;
typedef struct {
    SpWorld *world;
    NavNode *nodes;
    NavLink *links;
    unsigned count, edges;
    unsigned char *pairs;
    size_t pairBytes;
    struct NavSearch *search;
} Nav;

/* Returns a diagnostic or NULL. Storage belongs to the level. */
const char *NavLoad(Nav *, SpWorld *, const unsigned char *, size_t);
int NavHeader(const void *, size_t);
int NavProbe(SpWorld *, const void *, size_t, const char *);
#endif
