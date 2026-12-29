/* CoD2x uses the Mac system report field order. Linux keeps no change
 * history, and the report needs neither the hostname nor a login name. */
#include "PC/qcommon/cod2x.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/utsname.h>
#include <unistd.h>

void Sys_Cod2xMachineHistory(Cod2xMachineHistory *out)
{
    struct utsname kernel;
    const char *language = getenv("LANG");
    const char *country = language && strlen(language) >= 5 && language[2] == '_' ? language + 3 : "??";
    memset(out, 0, sizeof(*out));
    snprintf(out->system, sizeof(out->system), "%.64s\nLinux\n\n%.2s\n\n\n%s",
             uname(&kernel) == 0 ? kernel.release : "", country, geteuid() == 0 ? "admin" : "user");
}

void Sys_Cod2xMachineHistoryClear(void)
{
    /* No registry or previous identifiers to clear. */
}
