#include "probe.h"
#include "vehicle.h"
#include "collision.h"
#include "surface.h"

const char *VehicleTerrain(SpWorld *world, const float at[3])
{
    float top[3] = {at[0],at[1],at[2]+48}, bottom[3] = {at[0],at[1],at[2]-64};
    vec3_t point = {0};
    trace_t hit;
    SpTrace(world,&hit,top,bottom,point,point,0x02810011);
    unsigned surface = ((unsigned)hit.surfaceFlags>>20)&31;
    return SpSurfaceName(hit.startsolid || hit.fraction >= 1 ? 0 : surface);
}
