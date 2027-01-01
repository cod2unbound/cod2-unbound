/* A translated server message can be longer than its text on the wire. */
#include "common_types.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static dvar_t language;
static const dvar_t *loc_language = &language;
static int g_currentAsian;
static char translation[1024], shown[256];
static int bold;

static const char *CG_Argv(int index) { assert(index == 1); return "NOTICE"; }
static const char *CL_GetConfigString(int index) { assert(index == 0x51f); return "NOTICE"; }
static const char *SEH_LocalizeTextMessage(const char *msg, const char *type, int error)
{
    assert(!strcmp(msg, "NOTICE") && type && !error);
    return translation;
}
static void Controls_GetConfig(void) {}
static int GetKeyBindingLocalizedString(const char *name, char *out)
{
    assert(!strcmp(name, "+use"));
    strcpy(out, "F");
    return 1;
}
static const char *UI_SafeTranslateString(const char *key) { return key; }
static void I_strncpyz(char *dest, const char *src, int size) { snprintf(dest, size, "%s", src); }
static void CG_GameMessage(const char *message) { bold = 0; snprintf(shown, sizeof shown, "%s", message); }
static void CG_BoldGameMessage(const char *message) { bold = 1; snprintf(shown, sizeof shown, "%s", message); }

#include "hud_messages_source.h"

static void checkMessage(const char *expected)
{
    char output[257];
    memset(output, '!', sizeof output);
    CG_TranslateHudElemMessage("NOTICE", "Center Print", output);
    assert(output[256] == '!' && !memcmp(output, expected, strlen(expected) + 1));
    memset(output, '!', sizeof output);
    CG_SafeTranslateHudElemString(1, output);
    assert(output[256] == '!' && !memcmp(output, expected, strlen(expected) + 1));
    const char *contexts[] = {"game message", "bold game message", "announcement message"};
    for (int i = 0; i < 3; ++i) {
        bold = -1;
        CG_ServerCommandMessage(contexts[i], i != 0);
        assert(bold == (i != 0) && !strcmp(shown, expected));
    }
}

int main(void)
{
    char expected[256];
    memset(expected, 'a', 255);
    expected[255] = 0;
    int lengths[] = {255, 256, 1023};
    for (int i = 0; i < 3; ++i) {
        memset(translation, 'a', lengths[i]);
        translation[lengths[i]] = 0;
        checkMessage(expected);
    }

    /* A whole double-byte character may fit exactly or straddle the cut. */
    g_currentAsian = 1;
    language.current.integer = 8;
    memcpy(translation + 253, "\xb0\xa1x", 4);
    memcpy(expected + 253, "\xb0\xa1", 3);
    checkMessage(expected);
    memcpy(translation + 253, "a\xb0\xa1", 4);
    expected[253] = 'a';
    expected[254] = 0;
    checkMessage(expected);

    g_currentAsian = 0;
    strcpy(translation, "Press [{+use}]");
    checkMessage("Press F");
    puts("PASS translated HUD, game and announcement messages at 255, 256 and 1023 bytes");
}
