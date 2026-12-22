/* The console part of CoD2x's crash, freeze and error reports on Windows
 * (Conbuf_AppendText in src/PC/win32/win_syscon.c, Cod2x_ConsoleLogs in
 * src/PC/qcommon/cod2x_report.c, both as they are). The console repeats every
 * command a player types. Each command here carries a password; none may be in
 * the text a report takes, whichever thread printed it, and the console window
 * must still show it. */
#include <sched.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* What the function uses of Windows and of its own file. */
typedef const char *LPCSTR;
#define FALSE 0
#define TRUE 1
#define EM_SETREADONLY 0xCF
#define EM_SETSEL 0xB1
#define EM_REPLACESEL 0xC2
#define EM_LINESCROLL 0xB6
#define EM_SCROLLCARET 0xB7
#define WM_SETREDRAW 0x0B
#define WM_SETTEXT 0x0C
#define CONSOLE_BUFFER_SIZE 32767
static struct { void *hwndBuffer; } s_wcd;
static unsigned char mainThread = 1;
static char shown[262144];
unsigned char Sys_IsMainThread(void) { return mainThread; }
static int GetWindowTextLength(void *window) { (void)window; return (int)strlen(shown); }
static long SendMessage(void *window, unsigned message, long w, long l)
{
    (void)window;
    (void)w;
    if (message == EM_REPLACESEL)
        strncat(shown, (const char *)l, sizeof(shown) - strlen(shown) - 1);
    return 0;
}
#define LPARAM long
#define WPARAM long

#include "report_console_source.h"

int main(void)
{
    static const char *const typed[] = {
        "]rcon login lantern-secret\n",
        "]/rcon login \"lantern-secret\"\n",
        "]^1rcon^7 login lantern-^2secret\n",
        "]set password lantern-secret\n",
        "]seta g_password lantern-secret\n",
        "]rcon_password lantern-secret\n",
        "]connect 127.0.0.1:28960; password lantern-secret\n",
        "\"password\" is: \"lantern-secret^7\" default: \"^7\"\n",
        "cod2x://connect/127.0.0.1:28960?password=lantern-secret\n",
    };
    static char logs[65536];
    int failures = 0;
    size_t i;
    int thread;

    s_wcd.hwndBuffer = &s_wcd;
    for (thread = 1; thread >= 0; --thread)
        for (i = 0; i < sizeof(typed) / sizeof(typed[0]); ++i) {
            mainThread = (unsigned char)thread;
            shown[0] = '\0';
            Conbuf_AppendText(typed[i]);
            Cod2x_ConsoleLogs(logs, sizeof(logs));
            if (strstr(logs, "secret") || strstr(logs, "127.0.0.1")) {
                fprintf(stderr, "in the report (%s thread): %s", thread ? "main" : "other", typed[i]);
                ++failures;
            }
            if (thread && !strstr(shown, "secret")) {
                fprintf(stderr, "missing from the console: %s", typed[i]);
                ++failures;
            }
        }
    if (strcmp(logs, "(no logs)\r\n")) {
        fprintf(stderr, "the report's console part is not empty\n");
        ++failures;
    }
    if (failures)
        fprintf(stderr, "report_console: %d failed\n", failures);
    else
        puts("report_console: all checks passed");
    return failures != 0;
}
