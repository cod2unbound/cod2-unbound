#ifndef CAMPAIGN_PRESENTATION_H
#define CAMPAIGN_PRESENTATION_H
#include "host.h"

enum { SP_TRACERS = 128, SP_RUMBLES = 64, SP_BLENDS = 512, SP_HUD = 128, SP_OBJECTIVES = 32, SP_SOUNDS = 128 };
typedef struct {
    int used, foreground;
    float x, y, width, height, scale, sort, color[3], alpha;
    float from, target;
    unsigned start, duration, clockEnd, clockPeriod;
    unsigned moveStart, moveTicks, scaleStart, scaleTicks;
    float moveFrom[2], moveTo[2], scaleFrom[2], scaleTo[2];
    char alignX[16], alignY[16], horizontal[20], vertical[20], font[24];
    char shader[128], text[512], label[512];
    unsigned char boundKey;
    /* The VM and the journal keep the target colour. Replaying the
       fade reconstructs its initial colour for the display. */
    float colorFrom[3];
    unsigned colorTicks;
} SpHud;

static inline void SpHudColor(const SpHud *e, unsigned tick, float out[3])
{
    unsigned elapsed = tick-e->start;
    float t = elapsed < e->colorTicks ? (float)elapsed/e->colorTicks : 1;
    for (int i = 0; i < 3; ++i)
        out[i] = t == 1 ? e->color[i] : e->colorFrom[i]+(e->color[i]-e->colorFrom[i])*t;
}

typedef struct {
    char state[16], text[512], icon[96];
    float location[3];
    int positioned, additional;
    unsigned markers, ringUntil;
    float points[32][3];
    char argument[64];
    SpId entity;
    /* The objective list can change silently after an announcement. */
    char notice[512], noticeArgument[64];
    unsigned noticeTick;
} SpObjective;
typedef struct {
    SpId source;
    char alias[128], notify[128];
    unsigned due;
    int master;
} SpSound;
typedef struct {
    SpId source;
    char low[128], high[128];
    float amount;
} SpBlend;
typedef struct {
    char room[64];
    float dry, wet;
    unsigned serial, fadeMs;
} SpReverb;
typedef struct {
    unsigned tick;
    float origin[3], scale, ms, radius;
} SpQuake;
typedef struct {
    unsigned def, tick;
    int loop;
    SpId source;
    float origin[3];
} SpRumble;
typedef struct {
    unsigned began;
    float from[3], to[3];
} SpTracer;
typedef struct {
    unsigned kickStart;
    float kickPitch, kickRoll;
    unsigned shock, shockStart, shockTicks, shockSerial;
    int sunOverride;
    float sunColor[3];
    unsigned tracerCount;
    SpTracer tracers[SP_TRACERS];
    SpRumble rumbles[SP_RUMBLES];
    SpQuake quakes[4];
    SpReverb reverb[2];
    char music[128];
    unsigned musicSerial, musicFadeMs;
    SpHud hud[SP_HUD];
    SpObjective objectives[SP_OBJECTIVES];
    SpSound sounds[SP_SOUNDS];
    SpBlend blends[SP_BLENDS];
    int current, skip, transition;
    char menu[48];
    char reply[48];
    int inverted, skill, recommended;
    float blur, blurFrom, blurTo;
    unsigned blurStart, blurTicks;
    unsigned hintUntil;
    char hint[512], movie[96], nextMap[96];
    /* Recreated by the display calls on replay. Never part of input. */
    unsigned char hintKeys[4], hintStyle;
} SpPresentation;
extern const SpField spTracerFields[], spRumbleFields[], spBlendFields[], spPresentationFields[], spHudFields[], spObjectiveFields[], spSoundFields[];
#endif
