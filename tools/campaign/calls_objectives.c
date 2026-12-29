#include "probe.h"
#include "mission.h"

extern int Scr_GetInt(unsigned);
extern void Scr_GetVector(unsigned, float *);
static SpPresentation *ui;

static SpHost *host;
void CallsObjectivesStart(SpPresentation *data, SpHost *level)
{
    ui = data;
    host = level;
}

static int Index(void)
{
    int i = Scr_GetInt(0);
    if ((unsigned)i >= SP_OBJECTIVES) Failure("objective-index",i);
    return i;
}

void CallsCurrent(void)
{
    ui->current = Index();
    for (int i = 0; i < SP_OBJECTIVES; ++i) ui->objectives[i].additional = 0;
}

void CallsAdditional(void)
{
    ui->objectives[Index()].additional = 1;
}

void CallsRing(void)
{
    ui->objectives[Index()].ringUntil = host->state.tick+1000/SP_TICK_MS;
}

void CallsMarker(void)
{
    SpObjective *o = ui->objectives + Index();
    unsigned index = Scr_GetInt(1);
    if (index >= 32) Failure("objective-position",index);
    float *point = o->points[index];
    Scr_GetVector(2,point);
    if (point[0] || point[1] || point[2]) o->markers |= 1u<<index;
    else o->markers &= ~(1u<<index);
}
