#ifndef CL_DEMO_CONTROL_H
#define CL_DEMO_CONTROL_H

typedef enum {
    DEMO_CAMERA_RECORDED,
    DEMO_CAMERA_FOLLOW,
    DEMO_CAMERA_FREE
} demoCameraMode_t;

typedef struct {
    int active;                 /* A control has been used in this recording. */
    int paused;
    unsigned int pendingSteps;
    int targetTime;             /* Absolute server time, also the seek destination. */
    unsigned int remainder;     /* Fractional milliseconds, in twentieths. */
    unsigned int speed;         /* Twentieths of a demo millisecond per client millisecond. */
    int lastRealtime;
    int clockStarted;
    int seeking;                /* A seek is advancing snapshots without playback audio. */
    int justSought;             /* The next frame's time was spent on the jump, not on playback. */
    int ended;                  /* The recording is over and its last picture stays. */
    demoCameraMode_t cameraMode;
    int followClientNum;        /* Only used in DEMO_CAMERA_FOLLOW. */
} demoControl_t;

extern demoControl_t cl_demoControl;

void CL_DemoControlRegisterCommands(void);
void CL_DemoControlRemoveCommands(void);
void CL_DemoControlReset(void);
void CL_DemoControlStart(void);
int CL_DemoControlAllowed(void); /* Says why not. */
void CL_DemoStarted(int withGame); /* from `demo`: whether the game was started with it */
int CL_DemoControlAdvance(int realtime, int nextSnapshotTime, int frozen);
float CL_DemoControlAudioRate(void); /* Zero means mute. */
int CL_DemoControlAudioPaused(void);

#endif
