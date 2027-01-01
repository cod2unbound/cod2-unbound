#ifndef COD2X_LAG147_H
#define COD2X_LAG147_H

#include <stdint.h>
#include <string.h>

enum {
    LAG_FRAME, LAG_TIMEOUT, LAG_LOSS, LAG_SERVER, LAG_JITTER,
    LAG_UPLOAD, LAG_RATE, LAG_SERVER_RATE, LAG_CAUSES
};

typedef struct {
    unsigned seen[8], count, last, peakTime;
    int shown, value;
} LagNotice;

typedef struct {
    unsigned slice;
    int offset, ping, delayed, lost, frame;
} LagColumn;

typedef struct {
    LagNotice notices[LAG_CAUSES];
    LagColumn columns[256];
    unsigned start, previousFrame, previousPacket, previousServer, disturbed;
    int active, havePacket, lastSequence, frameMs, frameOffset;
    int intervals[32], pings[32], missing[128];
    unsigned samples;
    float average;
} LagHistory;

static inline void Lag_Observe(LagHistory *h, int cause, int value, unsigned now)
{
    static const int threshold[] = {2, 1, 2, 2, 3, 3, 6, 6};
    static const int severe[] = {50, 0, 0, 100, 100, 100, 0, 0};
    LagNotice *n = h->notices + cause;
    if (now - h->start < 3000)
        return;
    n->seen[n->count++ % 8] = now;
    int recent = 0;
    for (unsigned i = 0; i < 8 && i < n->count; ++i)
        recent += now - n->seen[i] < 3000;
    if (recent < threshold[cause] && (!severe[cause] || value < severe[cause]))
        return;
    if (!n->shown || now - n->peakTime >= 3000 || value > n->value || cause == LAG_LOSS) {
        n->value = value;
        n->peakTime = now;
    }
    n->last = now;
    n->shown = 1;
}

static inline float Lag_Opacity(const LagNotice *n, unsigned now)
{
    unsigned elapsed = now - n->last;
    return !n->shown || elapsed >= 3000 ? 0 : elapsed <= 2500 ? 1 : (3000 - elapsed) * .002f;
}

static inline int Lag_Median(const int samples[32])
{
    int sorted[32], count = 0;
    for (int i = 0; i < 32; ++i) {
        if (samples[i] <= 0)
            continue;
        int j = count++;
        while (j && sorted[j - 1] > samples[i]) {
            sorted[j] = sorted[j - 1];
            --j;
        }
        sorted[j] = samples[i];
    }
    return count ? sorted[count / 2] : 0;
}

static inline LagColumn *Lag_Column(LagHistory *h, unsigned slice)
{
    LagColumn *column = h->columns + (slice & 255);
    if (column->slice != slice) {
        memset(column, 0, sizeof(*column));
        column->slice = slice;
    }
    return column;
}

static inline void Lag_Frame(LagHistory *h, unsigned now, int offset)
{
    if (!h->active) {
        h->start = h->previousFrame = now;
        h->active = 1;
    }
    unsigned dt = now - h->previousFrame;
    if (dt <= 100) {
        for (unsigned s = h->previousFrame / 25 + 1; s < now / 25; ++s) {
            LagColumn *column = Lag_Column(h, s);
            column->frame = 1;
            column->offset = h->frameOffset;
        }
    }
    LagColumn *column = Lag_Column(h, now / 25);
    if (!column->frame || offset > column->offset)
        column->offset = offset;
    column->frame = 1;
    h->frameOffset = offset;
    h->previousFrame = now;
    h->frameMs = dt > 60000 ? 60000 : (int)dt;
    if (dt && dt <= 60000) {
        if (h->average > 0 && dt >= 20 && dt >= 3 * h->average)
            Lag_Observe(h, LAG_FRAME, (int)dt, now);
        else if (h->average >= 40)
            Lag_Observe(h, LAG_FRAME, (int)h->average, now);
        h->average = h->average > 0 ? h->average + .05f * (dt - h->average) : dt;
    }
    if (h->havePacket && now - h->previousPacket > 250 + dt) {
        unsigned silence = now - h->previousPacket;
        if (silence > 4u * Lag_Median(h->intervals) + dt)
            Lag_Observe(h, LAG_TIMEOUT, (int)silence, now);
    }
}

static inline void Lag_Packet(LagHistory *h, unsigned now, unsigned server, int sequence,
                              int ping, int delayed, int rate, int maxPackets, int ownView)
{
    if (!h->active || (h->havePacket && sequence == h->lastSequence))
        return;
    unsigned gap = (unsigned)sequence - (unsigned)h->lastSequence;
    unsigned sent = server - h->previousServer, received = now - h->previousPacket;
    LagColumn *column = Lag_Column(h, now / 25);
    column->ping = ping > 999 ? 999 : ping;
    column->delayed = delayed;
    if (h->havePacket && gap && gap <= 1001 && sent && sent <= 10000 && received < 60000) {
        int lost = (int)gap - 1;
        int usual = Lag_Median(h->intervals), usualPing = Lag_Median(h->pings);
        int skipped = !lost && usual && sent * 10 >= (unsigned)usual * 18;
        int late = (int)received - (int)sent;
        unsigned sinceFrame = now - h->previousFrame;
        int tolerance = sinceFrame > (unsigned)h->frameMs ? (int)sinceFrame : h->frameMs;
        int jitter = late > 25 + tolerance;
        int i = h->samples % 32;
        h->missing[h->samples % 128] = lost;
        h->intervals[i] = !lost && !delayed ? (int)sent : 0;
        h->pings[i] = ping > 0 && ping < 999 ? ping : 0;
        ++h->samples;
        if (lost) {
            int missing = 0, count = h->samples < 128 ? (int)h->samples : 128;
            for (int j = 0; j < count; ++j)
                missing += h->missing[j];
            int percent = 100 * missing / (count + missing);
            Lag_Observe(h, LAG_LOSS, percent ? percent : 1, now);
            column->lost = 1;
        } else if (delayed) {
            Lag_Observe(h, rate < 25000 ? LAG_RATE : LAG_SERVER_RATE, rate, now);
        } else if (skipped) {
            Lag_Observe(h, LAG_SERVER, (int)sent - usual, now);
        }
        if (jitter)
            Lag_Observe(h, LAG_JITTER, late, now);
        if (lost || skipped || jitter) {
            h->disturbed = now;
        } else {
            for (unsigned s = h->previousPacket / 25 + 1; s < now / 25; ++s) {
                LagColumn *middle = Lag_Column(h, s);
                middle->ping = column->ping;
                middle->delayed = delayed;
            }
            int spacing = maxPackets > 0 ? 1000 / maxPackets : 33;
            if (ownView && now - h->disturbed > 500 && usualPing && ping < 999 &&
                ping - usualPing > 30 + spacing + tolerance)
                Lag_Observe(h, LAG_UPLOAD, ping - usualPing, now);
        }
    } else {
        memset(h->intervals, 0, sizeof(h->intervals));
        memset(h->pings, 0, sizeof(h->pings));
        h->samples = 0;
    }
    h->previousPacket = now;
    h->previousServer = server;
    h->lastSequence = sequence;
    h->havePacket = 1;
}
#endif
