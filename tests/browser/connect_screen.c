/* Capture the two loading titles from the production UI_DrawConnectScreen. */
#include "common_types.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>

static sharedUiInfo_t sharedUiInfo;
static LegacyHacks legacy, *legacyHacks = &legacy;
static clientActive_t *client, **imp_cl = &client;
static clientStatic_t cls;
static const char *g_mapname, *g_gametype;
static const char *titles[2];
static int count;

#define I_stricmp strcasecmp
#define imp_colorWhite NULL
#define imp_colorYellow NULL
#define CG_DrawInformation(loading) ((void)0)
#define UI_GetFontHandle(index, scale) NULL
#define UI_DisplayDownloadInfo(...) assert(0)
#define UI_ReplaceConversionString(...) NULL
#define UI_ReplaceConversions(...) NULL

static void GetClientState(uiClientState_t *state)
{
    *state = (uiClientState_t){ .connState = CA_LOADING };
}

static const char *UI_SafeTranslateString(const char *text)
{
    return !strcmp(text, "MP_TEAM") ? "Team game" : text;
}

static void UI_DrawCenteredText(const char *text, FontHandle font, float scale, float y,
                                const vec_t *color, int style)
{
    assert(count < 2 && y == (count ? 119 : 89));
    titles[count++] = text;
}

#include "connect_screen_source.h"

static void checkTitles(const char *type, const char *map, const char *typeTitle, const char *mapTitle)
{
    count = 0;
    g_gametype = type;
    g_mapname = map;
    UI_DrawConnectScreen();
    assert(count == 2);
    printf("%s / %s -> %s / %s\n", type, map, titles[0], titles[1]);
    assert(!strcmp(titles[0], typeTitle));
    assert(!strcmp(titles[1], mapTitle));
}

int main(void)
{
    sharedUiInfo.numGameTypes = sharedUiInfo.mapCount = 2;
    sharedUiInfo.gameTypes[0].gameType = "dm";
    sharedUiInfo.gameTypes[0].gameTypeName = "Solo";
    sharedUiInfo.gameTypes[1].gameType = "tdm";
    sharedUiInfo.gameTypes[1].gameTypeName = "MP_TEAM";
    sharedUiInfo.mapList[0].mapLoadName = "mp_a";
    sharedUiInfo.mapList[0].mapName = "Harbor";
    sharedUiInfo.mapList[1].mapLoadName = "mp_b";
    sharedUiInfo.mapList[1].mapName = "Village";

    checkTitles("TDM", "MP_B", "Team game", "Village");
    checkTitles("dm", "mp_custom", "Solo", "mp_custom");
    checkTitles("custom", "mp_a", "custom", "Harbor");
    checkTitles("custom", "mp_custom", "custom", "mp_custom");
}
