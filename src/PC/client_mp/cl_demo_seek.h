#ifndef CL_DEMO_SEEK_H
#define CL_DEMO_SEEK_H

/* Jumping to any moment of a recording. Times are milliseconds on the recording's own time line, as in
 * demo_facts.h: 0 is the first snapshot, and a map change adds nothing.
 *
 * Forward: every message is read and the game module takes every snapshot, without drawing. Back: the state
 * kept after the map's first message is put back in place, then forward. Another map is loaded like any other.
 * The last seconds before the target run with effects, marks and kill lines; sound stays off to the end. */

typedef enum {
    DEMO_SEEK_NONE,
    DEMO_SEEK_QUIET,  /* state only: no effects, marks, lines or menus */
    DEMO_SEEK_EFFECTS /* the last seconds: everything but sound and drawing */
} demoSeekStage_t;

typedef struct {
    int running;
    int from, to, now;
} demoSeekState_t;

#if COD2_RECONCILED && !defined(DEDICATED)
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
void CL_DemoSeekMusic(const char *alias);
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
static inline void CL_DemoSeekMusic(const char *alias) { (void)alias; }
#endif

#endif
