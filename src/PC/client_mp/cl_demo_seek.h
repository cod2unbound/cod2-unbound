#ifndef CL_DEMO_SEEK_H
#define CL_DEMO_SEEK_H

/* Jumping to any moment of a recording. Times are milliseconds on the recording's own time line, as in
 * demo_facts.h: 0 is the first snapshot, and a map change adds nothing.
 *
 * Forward: every message is read and the game module takes every snapshot, without drawing. Back: a state kept
 * on the way, the last one before the target, is put back in place, then forward. Without one it is the state
 * after the map's first message. Another map is loaded like any other.
 * The last seconds before the target run with effects, marks and kill lines; sound stays off to the end. */

typedef enum {
    DEMO_SEEK_NONE,
    DEMO_SEEK_QUIET,  /* state only: no effects, lines or menus; marks are noted and come with the next stage */
    DEMO_SEEK_EFFECTS /* the last seconds: everything but sound and drawing */
} demoSeekStage_t;

typedef struct {
    int running;
    int from, to, now;
} demoSeekState_t;

#if COD2_RECONCILED && !defined(DEDICATED)
/* Where the recording has set the loudness of everything and of each kind of sound, and the echo; not how far a
 * fade has come. */
typedef struct {
    float all;
    float channels[4][11];
    int channelsSet[4];
    struct {
        int set, room;
        float dry, wet;
    } echo[3];
} sndLevels_t;

/* The weapon in hand, one for each kind. */
enum { VIEW_WEAPONS = 129 };
typedef struct {
    short last;    /* the number of its last movement; -1: none */
    short playing; /* what its model does, and how far that has come */
    float time;
} viewWeapon_t;

void SND_KeepLevels(sndLevels_t *levels);
void SND_ReturnToLevels(const sndLevels_t *levels); /* at once */
void CG_KeepViewWeapons(viewWeapon_t *to);
void CG_ReturnToViewWeapons(const viewWeapon_t *from);
void CG_SkipViewWeapons(playerState_t *ps, int msec);

extern demoSeekStage_t cl_demoSeekStage;
extern int cl_demoSeekStepping; /* the game module runs a frame that is not drawn */

void CL_DemoSeekRegisterCommands(void);
void CL_DemoSeekRemoveCommands(void);
void CL_DemoSeekReset(void);

/* For the bar. A jump is carried out by the next client frames. */
int CL_DemoSeek(int time);                   /* 0: not possible */
int CL_DemoSeekRound(int next);              /* 0: the round before, or the start of this one */
int CL_DemoSeekCancel(void);                 /* stops where it is; 0: none was running */
void CL_DemoSeekState(demoSeekState_t *state);
int CL_DemoPosition(void);
int CL_DemoLength(void);                     /* 0 until the recording has been read */
const void *CL_DemoFacts(void);              /* a demoFacts_t; NULL until the recording has been read */

#if COD2_HOSTED
int CL_DemoSkipLater(int msec);              /* 1: so far on or back once the recording has been read */
const char *CL_DemoWaitingLine(void);        /* while a jump waits whose place is not known yet; else NULL */
#endif

/* Called by the client and the game module */
#if defined(COD2_CODX_147) && COD2_CODX_147
fileHandle_t FS_OpenMenuRecording(const char *path);
void CL_DemoMenuPath(const char *path);
#endif
void CL_DemoOpened(const char *name);
void CL_DemoStartAt(const char *time);
void CL_DemoSeekFrame(void);
void CL_DemoFactsFrame(void);
int CL_DemoHoldAtEnd(void);
void CL_DemoServerLeft(void);
void CL_DemoNewGame(void);
void CL_DemoMessageRead(void);
void CL_DemoRememberDvar(const char *name); /* before the recording changes a setting */
void CL_DemoDvarChanged(const char *name);  /* after it */
const char *CL_DemoSavedValue(const char *name, const char *now); /* for the player's file */
void CL_DemoSeekAmbient(void);
int CL_DemoSeekReturned(void); /* 1, once: this first snapshot follows a place that has its own loudness */
void CL_DemoSeekMusic(const char *alias);
/* 1: left out for now. A bullet hole or another mark is noted once, with the snapshot it came with, and made
 * again when a jump gets close to its target. */
int CL_DemoMark(MaterialHandle material, const vec_t *origin, const vec_t *dir, float orientation, const vec_t *color,
                float radius);
void CL_DemoMarksGone(void); /* a new round took them all away */
#else
#define cl_demoSeekStage DEMO_SEEK_NONE
#define cl_demoSeekStepping 0
static inline void CL_DemoSeekRegisterCommands(void) {}
static inline void CL_DemoSeekRemoveCommands(void) {}
static inline void CL_DemoSeekReset(void) {}
static inline void CL_DemoOpened(const char *name) { (void)name; }
static inline void CL_DemoStartAt(const char *time) { (void)time; }
static inline int CL_DemoSeekCancel(void) { return 0; }
static inline void CL_DemoSeekFrame(void) {}
static inline void CL_DemoFactsFrame(void) {}
static inline int CL_DemoHoldAtEnd(void) { return 0; }
static inline void CL_DemoNewGame(void) {}
static inline void CL_DemoMessageRead(void) {}
static inline void CL_DemoRememberDvar(const char *name) { (void)name; }
static inline void CL_DemoDvarChanged(const char *name) { (void)name; }
static inline const char *CL_DemoSavedValue(const char *name, const char *now) { (void)name; return now; }
static inline void CL_DemoSeekAmbient(void) {}
static inline int CL_DemoSeekReturned(void) { return 0; }
static inline void CL_DemoSeekMusic(const char *alias) { (void)alias; }
static inline int CL_DemoMark(MaterialHandle material, const vec_t *origin, const vec_t *dir, float orientation,
                              const vec_t *color, float radius)
{
    (void)material, (void)origin, (void)dir, (void)orientation, (void)color, (void)radius;
    return 0;
}
static inline void CL_DemoMarksGone(void) {}
#endif

#endif
