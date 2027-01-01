/* The Python fixture supplies only a temporary root and a loopback URL.
   Use the real HTTP transport, with a synchronous worker for teardown. */
#include "PC/qcommon/cod2x_http.h"
#include <assert.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
static int starts;
static int RunHere(void (*run)(void *), void *context)
{
    ++starts;
    run(context);
    return 1;
}
#define Cod2x_ThreadStart RunHere
#include "PC/qcommon/cod2x_language147.c"
const char *Dvar_GetString(const char *s)
{
    assert(!strcmp(s,"fs_basepath") || !strcmp(s,"fs_homepath"));
    return ".";
}
const char *Cod2x_Hwid(void) { return "00000000000000000000000000000000"; }
int SEH_GetCurrentLanguage(void) { return 7; }
const char *SEH_GetLanguageName(int language) { assert(language == 7); return "polish"; }

int main(int argc, char **argv)
{
    assert(argc == 2 && getenv("COD2X_TEST_LANGUAGE_URL"));
    LangJob check = {0};
    assert(!LanguageEndpoint(&check) || !strncmp(check.endpoint,"http://127.0.0.1:",17));
    assert(!LanguagePath("fonts/../profile.cfg") && !LanguagePath("localizedstrings/a.cfg"));
    assert(LanguagePath("fonts/polish/body") && LanguagePath("materials/fonts/body"));
    Cod2x_LanguageCapture();
    setenv(COD2X_LANGUAGE_CONSENT_ENV, "1", 1);
    Cod2x_LanguageCapture();
    Cod2x_HttpInit();
    Cod2x_LanguageFrame();
    Cod2x_LanguageFrame();
    assert(starts == atoi(argv[1]));
}
