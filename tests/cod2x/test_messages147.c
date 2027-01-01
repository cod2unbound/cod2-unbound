#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "PC/cgame_mp/cg_servercmds_mp.c"

extern void CG_SafeTranslateHudElemString(int index, char *out);

static char input[1025];
const char *CL_GetConfigString(int index) { (void)index; return input; }
const char *SEH_LocalizeTextMessage(const char *text, const char *context, int error)
{
    (void)context; (void)error;
    return text;
}
void Controls_GetConfig(void) {}
const char *UI_SafeTranslateString(const char *key) { return key; }
void I_strncpyz(char *dest, const char *src, int size) { snprintf(dest, size, "%s", src); }
int GetKeyBindingLocalizedString(const char *binding, char *text)
{
    assert(!strcmp(binding, "jump"));
    strcpy(text, "Space");
    return 1;
}

int main(void)
{
    char message[1024] = "stale", element[256] = "stale", chat[6];
    memset(input, 'x', 1023);
    CG_TranslateHudElemMessage(input, "message", message);
    assert(!strcmp(input, message));
    CG_SafeTranslateHudElemString(1, element);
    assert(!element[0]);
    strcpy(input + 1015, "[{jump}]");
    CG_TranslateHudElemMessage(input, "message", message);
    assert(strlen(message) == 1020 && !strcmp(message + 1015, "Space"));
    memset(input, 'x', 1024);
    CG_TranslateHudElemMessage(input, "message", message);
    assert(!message[0]);
    CG_CopyCleanChatString(chat, sizeof(chat), "abc\xe2\x82\xac");
    assert(!strcmp(chat, "abc"));
    CG_CopyCleanChatString(chat, sizeof(chat), "a\x19" "b\xe2\x82\xac!");
    assert(!strcmp(chat, "ab\xe2\x82\xac"));
    puts("PASS long messages, binding expansion, small HUD elements and chat boundaries");
}
