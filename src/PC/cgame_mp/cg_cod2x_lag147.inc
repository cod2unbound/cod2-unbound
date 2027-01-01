#include "PC/qcommon/cod2x_lag147.h"
#include <time.h>

static LagHistory lagHistory;
static struct {
    int running;
    unsigned start, frames, packets, lost, delayed, highPing, worst;
    uint64_t frameTime, pingTime;
    unsigned measured;
} lagRecording;

void CG_Cod2xLagReset(void)
{
    memset(&lagHistory, 0, sizeof(lagHistory));
}

void CG_Cod2xLagPacket(const clSnapshot_t *snap, int ownView)
{
    if (lagRecording.running) {
        ++lagRecording.packets;
        lagRecording.delayed += snap->snapFlags & 1;
        if (snap->ping > 0 && snap->ping < 999) {
            ++lagRecording.measured;
            lagRecording.pingTime += snap->ping;
            if ((unsigned)snap->ping > lagRecording.highPing)
                lagRecording.highPing = snap->ping;
        }
        unsigned gap = (unsigned)snap->messageNum - (unsigned)lagHistory.lastSequence;
        if (lagHistory.havePacket && gap > 1 && gap <= 1001)
            lagRecording.lost += gap - 1;
    }
    Lag_Packet(&lagHistory, Sys_Milliseconds(), snap->serverTime, snap->messageNum,
               snap->ping, snap->snapFlags & 1, Dvar_GetInt("rate"), Dvar_GetInt("cl_maxpackets"), ownView);
}

void CG_Cod2xLagRecord(void)
{
    extern qboolean FS_WriteFile(const char *, const void *, int);
    extern void Com_Printf(const char *, ...);
    unsigned now = Sys_Milliseconds();
    if (!lagRecording.running) {
        memset(&lagRecording, 0, sizeof(lagRecording));
        lagRecording.start = now;
        lagRecording.running = 1;
        Com_Printf("Recording lagometer data. Run lagometer again to save it.\n");
        return;
    }
    lagRecording.running = 0;
    char name[96], report[512];
    time_t stamp = time(NULL);
    struct tm *date = localtime(&stamp);
    if (!date || !strftime(name, sizeof(name), "lagometer_%Y-%m-%d_%H-%M-%S.txt", date))
        return;
    int n = snprintf(report, sizeof(report),
                     "Elapsed %.2f s\nFrames %u\nAverage frame %.2f ms\nLongest frame %u ms\n"
                     "Snapshots %u\nLost %u\nRate delayed %u\nAverage ping %.2f ms\nHighest ping %u ms\n",
                     (now - lagRecording.start) / 1000.0, lagRecording.frames,
                     lagRecording.frames ? (double)lagRecording.frameTime / lagRecording.frames : 0,
                     lagRecording.worst, lagRecording.packets, lagRecording.lost, lagRecording.delayed,
                     lagRecording.measured ? (double)lagRecording.pingTime / lagRecording.measured : 0,
                     lagRecording.highPing);
    if (n > 0 && (size_t)n < sizeof(report) && FS_WriteFile(name, report, n))
        Com_Printf("Saved lagometer data to %s\n", name);
}

static void CG_Cod2xLagFrame(int offset)
{
    Lag_Frame(&lagHistory, Sys_Milliseconds(), offset);
    if (lagRecording.running) {
        ++lagRecording.frames;
        lagRecording.frameTime += lagHistory.frameMs;
        if ((unsigned)lagHistory.frameMs > lagRecording.worst)
            lagRecording.worst = lagHistory.frameMs;
    }
}

static void CG_Cod2xLagDraw(void)
{
    static const char *const labels[LAG_CAUSES] = {
        "Long frame (%d ms)", "No data for %d ms", "Packet loss %d%%", "Server delay %d ms",
        "Network jitter %d ms", "Upload delay %d ms", "Low rate setting (%d)", "Server rate limit"
    };
    unsigned now = Sys_Milliseconds();
    UI_DrawHandlePic(-55, -140, 48, 48, 3, 3, NULL, cgs->media.lagometerMaterial);
    for (unsigned i = 0; i < 48; ++i) {
        unsigned slice = now / 25 - i;
        const LagColumn *column = &lagHistory.columns[slice & 255];
        if (column->slice != slice)
            continue;
        float x = -8 - (float)i;
        if (column->frame && column->offset) {
            float h = fminf(16, fabsf((float)column->offset) * (16.0f / 300));
            CL_DrawStretchPic(x, column->offset > 0 ? -124 - h : -124, 1, h, 3, 3, 0, 0, 0, 0,
                              column->offset > 0 ? colorYellow : colorBlue, cgs->media.whiteMaterial);
        }
        if (column->ping > 0 || column->lost) {
            float h = column->lost ? 24 : fminf(24, column->ping * (24.0f / 900));
            CL_DrawStretchPic(x, -92 - h, 1, h, 3, 3, 0, 0, 0, 0,
                              column->lost ? colorRed : column->delayed ? colorYellow : colorGreen,
                              cgs->media.whiteMaterial);
        }
    }
    if (cg_nopredict->current.enabled || cg_synchronousClients->current.enabled)
        CG_DrawBigDevString(-55, -140, "snc", 1, 9);
    if (lagRecording.running)
        CG_DrawSmallDevStringColor(620, 327, "Recording", colorRed, 6);
    if (!Dvar_GetBool("cg_drawLagometerInfo") || cg->demoType == DEMO_TYPE_CLIENT)
        return;
    int lines = 0;
    for (int i = 0; i < LAG_CAUSES && lines < 2; ++i) {
        const LagNotice *notice = lagHistory.notices + i;
        float alpha = Lag_Opacity(notice, now);
        if (!alpha)
            continue;
        float color[4] = {1, .35f, .35f, alpha};
        if (i == LAG_SERVER || i == LAG_SERVER_RATE) {
            color[0] = .8f; color[1] = .5f; color[2] = 1;
        } else if (i == LAG_RATE || i == LAG_FRAME) {
            color[1] = i == LAG_RATE ? 1 : .6f;
        }
        char label[80];
        snprintf(label, sizeof(label), labels[i], notice->value);
        CG_DrawSmallDevStringColor(620, 390 + lines * 13, label, color, 6);
        ++lines;
    }
}
