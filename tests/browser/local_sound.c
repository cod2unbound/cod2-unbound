/* Capture local sound arguments while the network client swaps snapshot slots. */
#include "common_types.h"
#include "PC/client_mp/cl_demo_seek.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

extern int CG_PlayClientSoundAliasByName(const char *name);
extern int CG_PlayClientSoundAlias(snd_alias_list_t *list);

cg_t cgArray[1];
demoSeekStage_t cl_demoSeekStage; /* no jump in a recording */
unsigned char cgsArray[sizeof(cgs_t)];
const dvar_t *cg_subtitleMinTime, *cg_subtitleWidthStandard, *cg_subtitleWidthWidescreen;
static snd_alias_t sample;
static snd_alias_list_t sounds;
static int calls;

snd_alias_t *CL_PickSoundAlias(const char *name)
{
    assert(!strcmp(name, "local"));
    return &sample;
}

snd_alias_t *Com_PickSoundAliasFromList(snd_alias_list_t *list)
{
    assert(list == &sounds);
    return &sample;
}

void CL_SubtitlePrint(const char *text, int duration, int width)
{
    assert(0);
}

int SND_PlaySoundAlias(const snd_alias_t *alias, int entity, const vec_t *origin,
                       int timeshift, snd_alias_system_t system)
{
    const playerState_t *player = &cgArray[0].nextSnap->ps;
    assert(alias == &sample && !timeshift && system == SASYS_CGAME);
    assert(entity == player->clientNum);
    assert(!memcmp(origin, player->origin, sizeof(player->origin)));
    ++calls;
    return 125;
}

int main(void)
{
    for (int i = 0; i < 2; ++i) {
        snapshot_t *snap = &cgArray[0].activeSnapshots[i];
        snap->ps.clientNum = 7 + i;
        snap->ps.origin[0] = 100.5f + i;
        snap->ps.origin[1] = -320.25f;
        snap->ps.origin[2] = 48.0f;
        cgArray[0].nextSnap = snap;
        assert(CG_PlayClientSoundAliasByName("local") == 125);
        assert(CG_PlayClientSoundAlias(&sounds) == 125);
    }
    assert(calls == 4);
    puts("PASS local sound by name and list on both snapshots");
}
