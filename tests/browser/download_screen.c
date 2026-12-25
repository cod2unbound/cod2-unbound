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

int main(void)
{
    checkTransfer(11886, 2048, "test.iwd (17%)",
                  "(2 EXE_KILOBYTE EXE_OF 11 EXE_KILOBYTE EXE_COPIED)", NULL);
    checkTransfer(11886, 8192, "test.iwd (68%)",
                  "(8 EXE_KILOBYTE EXE_OF 11 EXE_KILOBYTE EXE_COPIED)", "2 EXE_KILOBYTE/EXE_SECONDS");
    checkTransfer(0, 4095, "test.iwd", "(3 EXE_KILOBYTE EXE_OF 0 EXE_BYTES EXE_COPIED)", NULL);
    checkTransfer(0, 4096, "test.iwd", "(4 EXE_KILOBYTE EXE_COPIED)", "1 EXE_KILOBYTE/EXE_SECONDS");
    printf("PASS download labels, counts and rate at scale %.2f and row spacing %.0f\n",
           expectedScale, spacing);
}
