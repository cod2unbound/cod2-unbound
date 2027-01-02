#ifndef CAMPAIGN_NAV_H
#define CAMPAIGN_NAV_H
#include "world.h"

enum { NAV_ALLY = 1, NAV_AXIS = 2, NAV_BOTH = 3, NAV_NEUTRAL = 4 };
enum { NAV_STAND = 1, NAV_CROUCH = 2, NAV_PRONE = 4, NAV_ANY = 7, NAV_AIR = 8, NAV_CLIMB = 16,
       NAV_WINDOW = 32, NAV_DROP = 64, NAV_PLAYER = 128, NAV_STEP = 256, NAV_SIGHT = 2048,
       NAV_MOUNT = 512, NAV_DESCEND = 1024, NAV_STEP_DOWN = 4096, NAV_STEP_UP = 8192,
       NAV_CROUCH_JUMP = 16384, NAV_HIGH_DROP = 32768, NAV_WALK = 65536,
       NAV_HOP_STEPS = 20, NAV_CLIMB_STEPS = 36, NAV_MOUNT_STEPS = 20,
       NAV_WINDOW_STEPS = 32, NAV_DROP_STEPS = 20, NAV_WALK_UNITS = 6 };
/* Estimate for elevated walking marks: standing height plus one step. */
enum { NAV_MARK_DROP = 72 + 18, NAV_APPROACH = 192 };
/* surfaceflags.c assigns playerclip and monsterclip separate bits. */
enum { NAV_PLAYER_MASK = 0x02810011, NAV_SOLDIER_MASK = 0x02820011 };
/* SightTracePassed includes opaque clips. A shot or blast uses its
   own obstruction mask, even when both traces have zero width. */
static inline int NavRayMask(int flags)
{
    return flags & NAV_SIGHT ? 0x02801803 : 0x02802001;
}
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
    int wallHop, clearance, stances, ladder, window; /* authored traversal and derived hull tests */
    int drop;
    unsigned char playerCollision, playerStances; /* optional test driver cache */
    unsigned short ledge;
} NavLink;
static inline int NavArcSteps(const NavLink *edge)
{
    /* The crouched drop script plays jump_across_72, 28 frames at 30 Hz. */
    if (edge->ledge == NAV_CROUCH_JUMP) return 19;
    /* jump_down_96 runs for 31 frames at 30 Hz. */
    if (edge->ledge == NAV_HIGH_DROP) return 21;
    /* The low wall clips run for 19 and 26 frames at 30 Hz. */
    if (edge->ledge == NAV_STEP_DOWN) return 13;
    if (edge->ledge == NAV_STEP_UP) return 18;
    return edge->window ? NAV_WINDOW_STEPS : edge->drop ? NAV_DROP_STEPS : NAV_HOP_STEPS;
}

static inline int NavArcHull(const NavLink *edge)
{
    return NAV_CROUCH|NAV_AIR|(edge->window ? NAV_WINDOW : edge->drop ? NAV_DROP : edge->ledge);
}
typedef struct { float lo[3], hi[3]; } NavBounds;
typedef struct {
    char name[64];
    float pos[3], radius, height, planes[2][2];
    unsigned expires;
    int teams;
} NavDanger;
typedef struct {
    SpId who;
    int team, stances;
    int avoid; /* temporary occupied destination, or -1 */
} NavAgent;
enum { NAV_HIT_VEHICLE = 3 };
typedef int (*NavTrace)(void *, const float *, const float *, int stance);
typedef struct {
    SpWorld *world;
    int groundMarks; /* Scripted combatants stand below elevated path markers. */
    int playerPaths, playerDirty; /* Optional test driver cache. */
    NavTrace trace; /* stance zero is a point sight test */
    void *context;
    int (*changed)(void *);
    int (*blockBrush)(void *, SpId, int);
    NavDanger dangers[64];
    unsigned dangerCount;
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
extern const SpField navNodeFields[], navLinkFields[], navDangerFields[];
int NavClaim(Nav *, unsigned, NavAgent);
void NavRelease(Nav *, SpId);
int NavBadPlace(Nav *, const char *, const float *, float, float, int, unsigned);
int NavArc(Nav *, const char *, const float *, float, float, int, unsigned, const float *, float, float);
int NavForget(Nav *, const char *);
int NavNearest(const Nav *, const float *, NavAgent);
int NavNext(Nav *, unsigned, unsigned, NavAgent, double *);
int NavDetour(Nav *, unsigned, unsigned, NavAgent, int occupied);
int NavWalkPlan(Nav *, unsigned, unsigned, NavAgent, float, const float *, int *);
int NavNextWithin(Nav *, unsigned, unsigned, NavAgent, float, double *);
int NavNextToMark(Nav *, unsigned, unsigned, NavAgent, int);
int NavAdmits(const Nav *, unsigned, NavAgent);
int NavAllowed(const Nav *, unsigned, NavAgent);
int NavSafeSegment(const Nav *, const float *, const float *, int);
int NavOpen(const Nav *, unsigned, unsigned, NavAgent);
float NavDistance2(const float *, const float *);
int NavWalkStep(const float *, const float *, float *);
int NavWalkClear(Nav *, const float *, const float *, int);
int NavDoorStep(Nav *, const NavNode *, const NavNode *, int, float *);
int NavStance(int mask);
int NavCollision(Nav *);
const NavLink *NavEdge(const Nav *, unsigned, unsigned);
void NavCheckLink(Nav *, const NavNode *, NavLink *);
void NavClimbPoint(const float *, const float *, int, float *);
int NavClimbSteps(const float *, const float *);
void NavHopPoint(const float *, const float *, int, int, int, int, float *);
void NavCheckLinks(Nav *);
void NavCheckPlayerLinks(Nav *);
void NavCheckNear(Nav *, const NavBounds *, unsigned);
#endif
