#include "cod2x_policy.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

const char *Dvar_GetString(const char *name)
{
    assert(!strcmp(name, "com_playerProfile"));
    return "default";
}

int main(void)
{
    const char *list[] = {"iw_00.iwd", "iw_CoD2x_01.iwd", "zpam334.iwd", "zpam335.iwd",
        "zpam_maps_v4.8bb28f35.iwd", "zpam_maps_v5.iwd", "foreign.iwd"};
    Cod2xIwdSelection s = {6, 0, 0, 0, 0, "", ""};
    char output[256], *argv[16];
    int n;
    assert(Cod2x_IwdAllowed("main", list[0], list, 7, &s));
    assert(Cod2x_IwdAllowed("main", list[1], list, 7, &s));
    assert(!Cod2x_IwdAllowed("main", list[2], list, 7, &s));
    assert(Cod2x_IwdStock("main/iw_CoD2x_01", "main", 5));
    assert(!Cod2x_IwdStock("main/iw_CoD2x_01", "main", 4));
    assert(!Cod2x_IwdStock("main/iw_25", "main", 6));
    assert(Cod2x_IwdStock("main/localized_english_iw11", "main", 0));
    assert(!Cod2x_IwdStock("main/LOCALIZED_english_iw11", "main", 0));
    assert(Cod2x_IwdStock("MAIN/localized_ENGLISH_IW11", "main", 0));
    /* Windows filename comparison folds case, backslash and colon. */
    assert(Cod2x_IwdStock("main/iw_00", "main", 0));
    assert(Cod2x_IwdStock("MAIN/iw_24", "main", 0));
    assert(Cod2x_IwdStock("main\\iw_00", "main", 0));
    assert(Cod2x_IwdStock("main:iw_00", "main", 0));
    assert(Cod2x_IwdStock("main\\localized_english_iw00", "main", 0));
    assert(Cod2x_IwdStock("main:localized_ENGLISH_IW00", "main", 0));
    assert(!Cod2x_IwdStock("main/LOCALIZED_foo_localized_english_iw00", "main", 0));
    assert(!Cod2x_IwdStock("main\\iw_CoD2x_01", "main", 5));
    assert(Cod2x_IwdStock("base\\main/localized_english_iw00", "base/main", 0));
    s.connecting = 1; s.version = 0; s.names = "zpam_maps_v4 zpam334";
#if defined(COD2_CODX_147) && COD2_CODX_147
    assert(Cod2x_IwdAllowed("main", list[1], list, 7, &s) == COD2X_IWD_STOCK);
    assert(Cod2x_IwdAllowed("main", "iw_CoD2x_02.iwd", list, 7, &s) == COD2X_IWD_STOCK);
    assert(Cod2x_IwdAllowed("main", "localized_CoD2x_01.iwd", list, 7, &s) == COD2X_IWD_STOCK);
    assert(!Cod2x_IwdAllowed("mod", list[1], list, 7, &s));
    assert(!Cod2x_IwdStock("main/iw_CoD2x_01extra", "main", 7));
    assert(!Cod2x_AssetDigest("iw_CoD2x_01.iwd.bak"));
    assert(!Cod2x_AssetDigest("iw_CoD2x_03.iwd"));
    assert(Cod2x_AssetMatches("main", list[1], Cod2x_AssetDigest(list[1])));
    assert(!Cod2x_AssetMatches("mods", list[1], Cod2x_AssetDigest(list[1])));
    assert(!Cod2x_AssetMatches("main", list[1], Cod2x_AssetDigest("iw_CoD2x_02.iwd")));
    s.game = "main";
    assert(!Cod2x_IwdAllowed("main", "random.iwd", list, 7, &s));
    s.game = "";
#else
    assert(!Cod2x_IwdAllowed("main", list[1], list, 7, &s));
#endif
    assert(Cod2x_IwdAllowed("main", list[2], list, 7, &s));
    assert(!Cod2x_IwdAllowed("main", list[3], list, 7, &s));
    assert(Cod2x_IwdAllowed("main", list[4], list, 7, &s));
    s.names = "/* zpam335 */ \"zpam334\" // zpam335";
    assert(Cod2x_IwdAllowed("main", list[2], list, 7, &s));
    assert(!Cod2x_IwdAllowed("main", list[3], list, 7, &s));
    s.names = "z";
    assert(!Cod2x_IwdAllowed("main", list[2], list, 7, &s));
    s.demo = 1;
    assert(Cod2x_IwdAllowed("movie", list[6], list, 7, &s));
    s.demo = 0; s.listen = 1;
    assert(!Cod2x_IwdAllowed("main", list[2], list, 7, &s));
    assert(Cod2x_IwdAllowed("main", list[3], list, 7, &s));
    assert(!Cod2x_IwdAllowed("main", list[4], list, 7, &s));
    assert(Cod2x_IwdAllowed("main", list[5], list, 7, &s));
    s.listen = 0; s.connecting = 0; s.game = "mods/pam";
    assert(Cod2x_IwdAllowed("mods/pam", list[6], list, 7, &s));
    assert(!Cod2x_IwdAllowed("pam", list[6], list, 7, &s));
    assert(Cod2x_IwdAllowed("MODS\\PAM", list[6], list, 7, &s));
    assert(Cod2x_IwdAllowed("base/mods/pam", list[6], list, 7, &s));
    assert(!Cod2x_IwdAllowed("othermods/pam", list[6], list, 7, &s));
    s.dedicated = 1;
    assert(Cod2x_IwdAllowed("main", list[6], list, 7, &s));
    assert(!strcmp(Cod2x_ConfigGame("pam", "players/default/config_mp.cfg"), "main"));
    assert(!strcmp(Cod2x_ConfigGame("pam", "players/inactive/config_mp.cfg"), "pam"));
    assert(!strcmp(Cod2x_ConfigGame("movie", "demos/a.dm_1"), "main"));
    assert(!strcmp(Cod2x_ConfigGame("movie", "movie.iwd"), "movie"));
    /* An empty path names the folder itself: its archives are listed from movie. */
    assert(!strcmp(Cod2x_ConfigGame("movie", ""), "movie"));
    Cod2x_IwdSystemInfo("zpam334");
    assert(Cod2x_IwdDirty(0) && !strcmp(Cod2x_IwdNames(), "zpam334"));
    assert(Cod2x_IwdDirty(1) && !Cod2x_IwdDirty(0));
    Cod2x_IwdSystemInfo("");
    assert(Cod2x_IwdDirty(1) && !Cod2x_IwdNames()[0]);
#if defined(COD2_CODX_147) && COD2_CODX_147
    n = Cod2x_Tokenize("\xef\xbb\xbfset name C09Œé%", 0, argv, output, sizeof(output));
    assert(n == 3 && !strcmp(argv[0], "set") && !strcmp(argv[2], "C09Œé%"));
    n = Cod2x_Tokenize("say привет", 0, argv, output, sizeof(output));
    assert(n == 2 && !strcmp(argv[1], "привет"));
#endif
    n = Cod2x_Tokenize("upload https://host/demo // comment", 16, argv, output, sizeof(output));
    assert(n == 2 && !strcmp(argv[1], "https://host/demo"));
    n = Cod2x_Tokenize("a /* block */ \"b \\\"c\\\"\" d", 16, argv, output, sizeof(output));
    assert(n == 3 && !strcmp(argv[1], "b \"c\""));
    n = Cod2x_Tokenize("one two three four", 2, argv, output, sizeof(output));
    assert(n == 2 && !strcmp(argv[1], "two three four"));
    assert(Cod2x_Tokenize("overlong", 16, argv, output, 4) == -1);
    puts("CoD2x IWD/config/tokenizer policy: passed");
    return 0;
}
