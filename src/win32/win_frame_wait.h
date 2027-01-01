#ifndef COD2_WIN_FRAME_WAIT_H
#define COD2_WIN_FRAME_WAIT_H

/* A reading can be almost a tick old. With four 1 ms ticks left it
 * takes more than 4 ms to overshoot the target. Leave room for a
 * 3 ms late wake and the next event pump. */
#define WIN_FRAME_SLICE_100NS 4000

static inline int WinFrame_CanSleep(int cap, int budget, int rawMsec)
{
    return cap > 0 && budget > 3 && budget <= 1000 && rawMsec >= 0 && rawMsec < budget - 3;
}
#endif
