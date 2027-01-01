#ifndef CAMPAIGN_TRACE_COUNTS_H
#define CAMPAIGN_TRACE_COUNTS_H
#include "common_types.h"
#include <string.h>

extern void *Sys_GetValue(int);
static inline TraceCheckCount *SpTraceCounts(void)
{
    TraceThreadInfo *thread = Sys_GetValue(3);
    return &thread->checkcount;
}

/* The next trace increments global before testing any stamp. Restarting
   the counter alone could make a previously visited surface disappear. */
static inline void SpClearTraceCounts(TraceCheckCount *counts, const clipMap_t *map)
{
    counts->global = 0;
    if (map->partitionCount)
        memset(counts->partitions,0,map->partitionCount * sizeof(*counts->partitions));
    if (map->edgeCount)
        memset(counts->edges,0,map->edgeCount * sizeof(*counts->edges));
    if (map->vertCount)
        memset(counts->verts,0,map->vertCount * sizeof(*counts->verts));
}
#endif
