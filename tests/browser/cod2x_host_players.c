/* sv_playerBroadcastLimit: with few enough players, a match hosted in a page sends everyone's place
 * to everyone, as a CoD2x server does.
 * Run with emcc -O2 -UNDEBUG -DWEB_BUILD=1 -DCOD2_CODX=1 -DCOD2_FEATURE_SCRIPT_NET=1 -w -Isrc
 * -Isrc/headers -Isrc/PC/qcommon -Isrc/web/seams -I. tests/browser/cod2x_host_players.c
 * -sERROR_ON_UNDEFINED_SYMBOLS=0 -o players.js && node players.js */
#include "PC/game_mp/g_main_mp.c"
#include <assert.h>
#include <stdio.h>

gentity_t g_entities[1024];
serverStatic_t svs;
static gclient_t clients[4];
static dvar_t limit;

static int sent(int allowed)
{
    int count = 0;
    limit.current.integer = allowed;
    for (int i = 0; i < 4; ++i)
        g_entities[i].r.broadcastTime = 0;
    G_RefreshPlayerBroadcast();
    for (int i = 0; i < 4; ++i)
        count += g_entities[i].r.broadcastTime == svs.time + 1;
    return count;
}

int main(void)
{
    sv_playerBroadcastLimit = &limit;
    svs.time = 5000;
    for (int i = 0; i < 4; ++i) {
        g_entities[i].client = &clients[i];
        g_entities[i].r.inuse = 1;
        g_entities[i].s.eType = GMAIN_ET_PLAYER;
        g_entities[i].health = i ? 100 : 0; /* one of them is dead: counted, not sent */
    }
    assert(sent(4) == 3 && !g_entities[0].r.broadcastTime);
    assert(sent(15) == 3);
    assert(sent(3) == 0);
    assert(sent(0) == 0);

    printf("CoD2x player broadcast on a browser host: pass\n");
    return 0;
}
