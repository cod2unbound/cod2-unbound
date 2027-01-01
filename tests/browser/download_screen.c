/* Capture the game's download text before and after the first rate estimate. */
#include "common_types.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static LegacyHacks legacy, *legacyHacks = &legacy;
static struct { struct { int realTime; } uiDC; } clockState, *uiInfo = &clockState;
static int tleEstimates[80], tleIndex;
static const char *etaText = "EXE_EST_TIME_LEFT", *xferText = "EXE_TRANS_RATE";
static const float imp_colorBlack[4], imp_colorRed[4], imp_colorLtGrey[4];
static struct { char text[160]; float x, y; } rows[7];
static int draws;
static char formatted[160];

#if COD2_CODX
static const float expectedScale = 0.35f, spacing = 20;
#else
static const float expectedScale = 0.5f, spacing = 25;
#endif

#define CL_BoxEllipsis() "\x85"
#define UI_FillRect(...) ((void)0)
#define UI_SafeTranslateString(key) (key)
#define CL_NormalizedTextScale(font, factor) (factor)
#define CL_TextWidth(text, limit, font) (6 * (int)strlen(text))
#define Com_sprintf snprintf
#define va(...) (snprintf(formatted, sizeof formatted, __VA_ARGS__), formatted)
#define UI_DrawText(text, limit, font, x, y, ha, vertical, factor, color, style) capture(text, x, y, factor)

static void capture(const char *text, float x, float y, float factor)
{
    assert(factor == expectedScale);
    assert(draws < 7 && strlen(text) < sizeof rows[0].text);
    strcpy(rows[draws].text, text);
    rows[draws].x = x;
    rows[draws].y = y;
    ++draws;
}

#include "download_screen_source.h"

static void checkTransfer(int total, int count, const char *name, const char *copied, const char *rate)
{
    legacy.cl_downloadSize = total;
    legacy.cl_downloadCount = count;
    legacy.cl_downloadTime = 100;
    clockState.uiDC.realTime = 3100;
    for (int i = 0; i < 80; ++i) tleEstimates[i] = 60;
    tleIndex = draws = 0;
    UI_DisplayDownloadInfo("test.iwd", 320, 89, NULL, 0.5f);

    const int started = rate != NULL;
    assert(draws == 6 + started);
    const char *labels[] = {"EXE_DOWNLOADING", etaText, xferText};
    for (int i = 0; i < 3; ++i) {
        assert(!strcmp(rows[i].text, labels[i]));
        assert(rows[i].x == 24 && rows[i].y == 299 + i * spacing);
    }
    assert(rows[3].x == 192 && rows[3].y == rows[0].y && !strcmp(rows[3].text, name));
    assert(rows[4].y == rows[1].y);
    // The first ETA replaces one of 80 initial 60-second samples.
    assert(!strcmp(rows[4].text, started && total ? "59 EXE_SECONDS" : "EXE_ESTIMATING"));
    assert(rows[5].y == (started ? 409 : 429) && !strcmp(rows[5].text, copied));
    if (started) {
        assert(rows[6].x == 200 && rows[6].y == rows[2].y);
        assert(!strcmp(rows[6].text, rate));
    }
}

static void checkPercent(int total, int count, const char *name)
{
    legacy.cl_downloadSize = total;
    legacy.cl_downloadCount = count;
    legacy.cl_downloadTime = 0;
    draws = 0;
    UI_DisplayDownloadInfo("test.iwd", 320, 89, NULL, 0.5f);
    assert(draws == 6 && !strcmp(rows[3].text, name));
}

static void checkWaiting(int now, int count, int waiting)
{
    clockState.uiDC.realTime = now;
    legacy.cl_downloadCount = count;
    draws = 0;
    UI_DisplayDownloadInfo("test.iwd", 320, 89, NULL, 0.5f);
    /* The full waiting sentence replaces both estimates. A translated
       ETA label alongside it can overlap the message. */
    assert(draws == (waiting ? 4 : 7));
    int name = waiting ? 1 : 3;
    assert(!strcmp(rows[name].text, "test.iwd (80%)"));
    assert((!strcmp(rows[name + 1].text, "Waiting for the server\x85")) == waiting);
    assert(strstr(rows[name + 2].text, "136.21 EXE_MEGABYTE"));
    if (!waiting) {
        assert(!strcmp(rows[1].text, etaText));
        assert(!strcmp(rows[2].text, xferText));
    }
}

int main(void)
{
    checkTransfer(11886, 2048, "test.iwd (17%)",
                  "(2 EXE_KILOBYTE EXE_OF 11 EXE_KILOBYTE EXE_COPIED)", NULL);
    checkTransfer(11886, 8192, "test.iwd (68%)",
                  "(8 EXE_KILOBYTE EXE_OF 11 EXE_KILOBYTE EXE_COPIED)", "2 EXE_KILOBYTE/EXE_SECONDS");
    checkTransfer(0, 4095, "test.iwd", "(3 EXE_KILOBYTE EXE_OF 0 EXE_BYTES EXE_COPIED)", NULL);
    checkTransfer(0, 4096, "test.iwd", "(4 EXE_KILOBYTE EXE_COPIED)", "1 EXE_KILOBYTE/EXE_SECONDS");
    /* The displayed percentage used to wrap just above 20 MiB on native clients. */
    const int mb = 1024 * 1024;
    checkPercent(100 * mb, 20 * mb, "test.iwd (20%)");
    checkPercent(100 * mb, 22 * mb, "test.iwd (22%)");
    checkPercent(170 * mb, 136 * mb, "test.iwd (80%)");
    checkPercent(178090148, 142826537, "test.iwd (80%)"); /* 136.21 of 169.84 MiB */
    checkPercent(2000 * mb, 1900 * mb, "test.iwd (95%)");
    assert(!strcmp(rows[5].text, "(1.85 EXE_GIGABYTE EXE_OF 1.95 EXE_GIGABYTE EXE_COPIED)"));

    /* A large transfer after a long wait also overflows a 32-bit ETA product. */
    legacy.cl_downloadTime = 100;
    clockState.uiDC.realTime = 1800100;
    draws = tleIndex = 0;
    UI_DisplayDownloadInfo("test.iwd", 320, 89, NULL, 0.5f);
    assert(draws == 7 && tleEstimates[0] == 95);
    legacy.cl_downloadTime = 100;
    legacy.cl_downloadSize = 178090148;
    const int paused = 142826537;
    checkWaiting(18100, paused, 0);
    checkWaiting(23099, paused, 0);
    checkWaiting(23100, paused, 1);
    checkWaiting(33100, paused, 1);
    checkWaiting(33200, paused + 1, 0);
    checkWaiting(39500, paused + 1, 1);
    legacy.cl_downloadTime = 36500;
    checkWaiting(39600, paused + 1, 0);
    printf("PASS download labels, counts and rate at scale %.2f and row spacing %.0f\n",
           expectedScale, spacing);
}
