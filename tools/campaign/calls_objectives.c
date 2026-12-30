#include "probe.h"
#include "mission.h"

#include <string.h>

extern int Scr_GetInt(unsigned);
extern unsigned Scr_GetNumParam(void);
extern void Scr_GetVector(unsigned, float *);
static SpPresentation *ui;

static SpHost *host;
void CallsObjectivesStart(SpPresentation *data, SpHost *level)
{
    ui = data;
    host = level;
}

static int Index(unsigned parameter)
{
    int i = Scr_GetInt(parameter);
    if ((unsigned)i >= SP_OBJECTIVES) Failure("objective-index",i);
    return i;
}

void CallsCurrent(void)
{
    /* A mission can select the same slot again after completing its
       previous task. Keep every selection, including simultaneous goals. */
    unsigned count = Scr_GetNumParam();
    int selected[SP_OBJECTIVES] = {0}, first = -1;
    for (unsigned n = 0; n < count; ++n) {
        int i = Index(n);
        if (!n) first = i;
        selected[i] = 1;
    }
    ui->current = first;
    for (int i = 0; i < SP_OBJECTIVES; ++i) {
        SpObjective *o = ui->objectives+i;
        o->additional = selected[i] && i != first;
        if (selected[i]) strcpy(o->state,"current");
        else if (!strcmp(o->state,"current")) strcpy(o->state,"active");
    }
}

void CallsAdditional(void)
{
    ui->objectives[Index(0)].additional = 1;
}

void CallsRing(void)
{
    ui->objectives[Index(0)].ringUntil = host->state.tick+1000/SP_TICK_MS;
}

void CallsMarker(void)
{
    SpObjective *o = ui->objectives + Index(0);
    unsigned index = Scr_GetInt(1);
    if (index >= 32) Failure("objective-position",index);
    float *point = o->points[index];
    Scr_GetVector(2,point);
    if (point[0] || point[1] || point[2]) o->markers |= 1u<<index;
    else {
        /* A script can remove the point from objective_add as slot zero
           before it adds the next destination. An explicit marker in
           that slot takes precedence over the original position. */
        if (!index && !(o->markers & 1u) && !o->entity.generation)
            o->positioned = 0;
        o->markers &= ~(1u<<index);
    }
}
