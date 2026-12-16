/* The compass uses the duration returned by the spatial sound driver.
 * Drive the production body with a known sample and a recording mixer. */
#include "common_types.h"
#include "imports.h"
#include "snd_rounding.h"
#include <assert.h>
#include <stdio.h>
static MssSound clip;
snd_local_t g_snd;
static snd_channelvolgroup levels;
static snd_enveffect room;
static struct MssLocal milesGlob;
static int clockRate, channelMs;
#define SND_GLOB_PTR (&g_snd)
#define SND_FindFree3DChannel(...) 0
#define Com_GetSoundFileMem(...) (&clip)
#define AIL_set_3D_sample_info(...) ((void)0)
#define SND_GetListenerIndexNearestToOrigin(...) 0
#define Vec3Distance(...) 0.0f
#define SND_Attenuate(...) 1.0f
#define SND_GetLerpedSlavePercentage(...) 1.0f
#define AIL_set_3D_sample_volume(...) ((void)0)
#define AIL_set_3D_sample_distances(...) ((void)0)
#define AIL_3D_sample_playback_rate(...) 44100
#define AIL_set_3D_sample_playback_rate(handle,rate) (clockRate=(rate))
#define SND_Set3DPosition(...) ((void)0)
#define AIL_set_3D_sample_loop_count(...) ((void)0)
#define AIL_set_3D_sample_effects_level(...) ((void)0)
#define AIL_set_3D_sample_offset(...) ((void)0)
#define AIL_resume_3D_sample(...) ((void)0)
#define SND_SetChannelInfo(i,e,a,b,l,o,v,p,c,r,total,...) (channelMs=(total))
#include "sample_body.h"

static void CheckDuration(float pitch, int delay, int expected)
{
    snd_alias_t alias = {0};
    vec3_t origin = {0};
    int ms = SND_StartAlias3DSample(&alias, &alias, 0, 1, origin, 1, pitch,
                                    0, 0, delay, 0, NULL, SASYS_CGAME);
    printf("pitch %.2f output %d Hz delay %d ms channel %d ms compass %d ms expected %d ms\n",
           pitch, clockRate, delay, channelMs, ms, expected);
    fflush(stdout);
    assert(clockRate == 44100 * pitch && channelMs == expected && ms == expected);
}

int main(void)
{
    g_snd.channelvol = &levels;
    g_snd.effect = &room;
    g_snd.timescale = 1;
    clip.info.samples = clip.info.rate = 44100;
    CheckDuration(1, 0, 1000);
    CheckDuration(2, 32, 532);
    CheckDuration(0.5f, 0, 2000);
    puts("PASS spatial duration");
}
