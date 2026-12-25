/* Exercise the console writer and its actual message windows after an obituary.
 * The CoD2x cases model released 1.4.6.8 text and stock-server events. */
#ifndef COD2_RELEASE_VERSION
#define COD2_RELEASE_VERSION "test"
#endif
#include "PC/client_mp/cl_console_mp.c"
#include <assert.h>
#include <stdio.h>

static MessageBuffer messages;
static clientActive_t active;
static clientActive_t *activeClient = &active;
void *imp_cl = &activeClient;
static dvar_t lifetimeSetting, widthSetting;
const dvar_t *cl_noprint;
const dvar_t *con_gamemessagetime = &lifetimeSetting;
const dvar_t *cg_gameMessageWidth = &widthSetting;

int Cod2x_PrintDoubleColors(void) { return 1; }
int Cod2x_TextEnabled(void) { return 0; }
void SV_Cod2xStripTextCodes(const char *text, char *out, size_t size) { assert(0); }
int ColorIndex(int c) { return c - '0'; }
char *CopyStringInternal(const char *text) { return (char *)text; }
void I_strncpyz(char *dest, const char *src, int size) { snprintf(dest, size, "%s", src); }

static void CheckDeathMessage(int columns, int configuredWidth, int expectedLines)
{
    const float color[3] = {1, 1, 1};
    memset(&con, 0, sizeof(con));
    memset(&messages, 0, sizeof(messages));
    con.initialized = 1;
    con.linewidth = columns;
    con.totallines = 8;
    con.messageBuffer = &messages;
    messages.minicon.lines = messages.minicon_lines;
    messages.minicon.count = 8;
    messages.gamemsg.lines = messages.gamemsg_lines;
    messages.gamemsg.count = 8;

    con.prevType = PMSG_CONSOLE;
    con.lineOffset = 1;
    con.textBuffer[0] = 0x758;
    active.serverTime = 100;
    lifetimeSetting.current.value = 0.0625f;
    widthSetting.current.integer = configuredWidth;
    CL_DeathMessagePrint("Attacker", color, "LongVictimName", color, "customicon",
                         1.4f, 1.4f, color, 0);

    assert(messages.minicon_lines[0].textBuffer[0] == 0x758);
    assert(messages.gamemsg_lines[0].endTime == 162);
    assert(messages.gamemsg.current_line == expectedLines);
#if COD2_CODX
    assert(registeredIconMaterialCount == 1);
    assert(strcmp(hudMsgIconMaterials[0], "customicon") == 0);
#else
    assert(registeredIconMaterialCount == 0);
#endif
}

int main(void)
{
    CheckDeathMessage(39, 36, 2);
    CheckDeathMessage(40, 36, 1);
#if COD2_CODX
    CheckDeathMessage(60, 20, 2);
#else
    CheckDeathMessage(60, 20, 1);
#endif
    puts("kill-feed window, expiry, wrap boundary and icon registration passed");
}
