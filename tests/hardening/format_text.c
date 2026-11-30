#include "common_types.h"
#include <assert.h>
#include <ctype.h>
#include <limits.h>
#include <setjmp.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int iCurrString;
static char szStrings[2][1024];
static dvar_t translate;
static const dvar_t *loc_translate = &translate;
static dvar_t warnings;
static dvar_t warningsAsErrors;
static const dvar_t *loc_warnings = &warnings;
static const dvar_t *loc_warningsAsErrors = &warningsAsErrors;
static jmp_buf localizationError;
static int expectedLocalizationError;
static level_locals_t level;
static gentity_t g_entities[1];
static char scoreboardMessage[1024];

static int SEH_IsDigit(int c)
{
    return isdigit((unsigned char)c);
}

static const char *SE_GetString(const char *reference)
{
    if (strcmp(reference, "GREETING") == 0)
        return "Hello, &&1!";
    if (strcmp(reference, "PAIR") == 0)
        return "&&2 met &&1.";
    return NULL;
}

static void Com_Printf(const char *fmt, ...)
{
    (void)fmt;
}

static void Com_Error(int code, const char *fmt, ...)
{
    if (expectedLocalizationError) {
        assert(code == ERR_DROP);
        assert(strcmp(fmt, "%s too long when translated: \"%s\"") == 0);
        longjmp(localizationError, 1);
    }
    fprintf(stderr, "unexpected error %d: %s\n", code, fmt);
    abort();
}

/* The engine's va(): two 1,024-byte slots; a longer result is an error. */
static const char *va(const char *format, ...)
{
    static char slots[2][1024];
    static int slot;
    char *text = slots[slot];
    va_list args;

    slot = (slot + 1) % 2;
    va_start(args, format);
    int written = vsnprintf(text, sizeof(slots[0]), format, args);
    va_end(args);
    if (written < 0 || (size_t)written >= sizeof(slots[0]))
        Com_Error(ERR_DROP, "va overrun");
    return text;
}

static int SV_GetClientPing(int clientNum)
{
    return 100 + clientNum;
}

static void SV_GameSendServerCommand(int clientNum, svscmd_type type, const char *text)
{
    assert(clientNum == 0 && type == SV_CMD_RELIABLE);
    assert(strlen(text) < sizeof(scoreboardMessage));
    snprintf(scoreboardMessage, sizeof(scoreboardMessage), "%s", text);
}

#include "format_text_source.h"

static void check_table_lines(void)
{
    char line[STRINGED_LINE_SIZE];
    const char *source = "REFERENCE LABEL // trailing comment\r\nENDMARKER";

    assert(CStringEdPackage_ReadLine(NULL, &source, line));
    assert(strcmp(line, "REFERENCE LABEL") == 0);
    assert(CStringEdPackage_ReadLine(NULL, &source, line));
    assert(strcmp(line, "ENDMARKER") == 0);
    assert(!CStringEdPackage_ReadLine(NULL, &source, line));

    char text[STRINGED_LINE_SIZE + sizeof("\nENDMARKER")];
    memset(text, 'a', STRINGED_LINE_SIZE);
    memcpy(text + STRINGED_LINE_SIZE, "\nENDMARKER", sizeof("\nENDMARKER"));
    source = text;
    assert(CStringEdPackage_ReadLine(NULL, &source, line));
    assert(strlen(line) == sizeof(line) - 1);
    assert(CStringEdPackage_ReadLine(NULL, &source, line));
    assert(strcmp(line, "ENDMARKER") == 0);
}

static void check_localized_messages(void)
{
    translate.current.enabled = 1;
    assert(strcmp(SEH_LocalizeTextMessage("GREETING\x15" "Ada", "test", LOCMSG_SAFE), "Hello, Ada!") == 0);
    assert(strcmp(SEH_LocalizeTextMessage("PAIR\x15" "Ada\x15" "Bea", "test", LOCMSG_SAFE), "Bea met Ada.") == 0);
    assert(SEH_LocalizeTextMessage("UNKNOWN", "test", LOCMSG_NOERR) == NULL);

    char text[sizeof(szStrings[0]) + 1];
    memset(text, 'a', sizeof(text) - 1);
    text[sizeof(text) - 1] = '\0';
    translate.current.enabled = 0;
    const char *result = SEH_LocalizeTextMessage(text, "test", LOCMSG_SAFE);
    assert(strlen(result) == sizeof(szStrings[0]) - 1);
    assert(memcmp(result, text, strlen(result)) == 0);
}

static void check_localization_developer_error(void)
{
    /* The pre-insertion estimate reaches the threshold, even though the
       completed substitution fits after replacing the three-byte marker. */
    char message[5 + 1021 + 1] = "\x15" "&&1\x15";
    char *argument = message + 5;
    memset(argument, 'a', 1021);
    message[sizeof(message) - 1] = '\0';
    warnings.current.enabled = 1;
    warningsAsErrors.current.enabled = 1;
    assert(strcmp(SEH_LocalizeTextMessage(message, "test", LOCMSG_NOERR), argument) == 0);
    expectedLocalizationError = 1;
    if (!setjmp(localizationError)) {
        SEH_LocalizeTextMessage(message, "test", LOCMSG_SAFE);
        assert(!"developer warning did not raise ERR_DROP");
    }
    expectedLocalizationError = 0;

    /* One component longer than its buffer is still "too long": the copy is
       cut, the check is not. */
    char component[1024 + 1];
    memset(component, 'b', sizeof(component) - 1);
    component[sizeof(component) - 1] = '\0';
    expectedLocalizationError = 1;
    if (!setjmp(localizationError)) {
        SEH_LocalizeTextMessage(component, "test", LOCMSG_SAFE);
        assert(!"an over-long component did not raise ERR_DROP");
    }
    expectedLocalizationError = 0;

    warningsAsErrors.current.enabled = 0;
    assert(strcmp(SEH_LocalizeTextMessage(message, "test", LOCMSG_SAFE), argument) == 0);
    warnings.current.enabled = 0;
}

static void check_scoreboard(void)
{
    static gclient_t clients[GCMDS_MAX_CLIENTS];
    level.clients = clients;
    level.numConnectedClients = 2;
    level.teamScores[TEAM_AXIS] = 4;
    level.teamScores[TEAM_ALLIES] = 5;
    for (int i = 0; i < GCMDS_MAX_CLIENTS; ++i) {
        level.sortedClients[i] = i;
        clients[i].sess.connected = CON_CONNECTED;
        clients[i].sess.score = 10 + i;
    }

    DeathmatchScoreboardMessage(g_entities);
    assert(strcmp(scoreboardMessage, "b 2 4 5 0 10 100 0 0 1 11 101 0 0") == 0);

    level.numConnectedClients = GCMDS_MAX_CLIENTS;
    for (int i = 0; i < GCMDS_MAX_CLIENTS; ++i) {
        clients[i].sess.score = INT_MAX;
        clients[i].sess.deaths = INT_MAX;
    }
    DeathmatchScoreboardMessage(g_entities);
    char *end;
    int rowCount = (int)strtol(scoreboardMessage + 1, &end, 10);
    assert(rowCount > 0 && rowCount < GCMDS_MAX_CLIENTS);
    for (int i = 0; i < 2 + 5 * rowCount; ++i) {
        const char *field = end;
        strtol(field, &end, 10);
        assert(end != field);
    }
    assert(*end == '\0');
}

static void check_game_type_menu_names(void)
{
    /* Stock menus name a menu per game type with one "%s". */
    assert(strcmp(Script_GameTypeMenuName("settings_%s", "tdm"), "settings_tdm") == 0);
    assert(strcmp(Script_GameTypeMenuName("plain", "tdm"), "plain") == 0);
    assert(strcmp(Script_GameTypeMenuName("100%%_%s", "sd"), "100%_sd") == 0);
    /* Any other directive is part of the name, never formatting. */
    static const char *const literal[] = {"a%n%n", "%s_%s", "%x%s", "%", "%d"};
    for (size_t i = 0; i < sizeof(literal) / sizeof(literal[0]); ++i)
        assert(Script_GameTypeMenuName(literal[i], "tdm") == literal[i]);
}

int main(void)
{
    check_table_lines();
    check_localized_messages();
    check_localization_developer_error();
    check_scoreboard();
    check_game_type_menu_names();
    puts("format text: line advancement, translated arguments, clipped text, complete score rows and menu names pass");
    return 0;
}
