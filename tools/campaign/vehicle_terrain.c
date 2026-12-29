/* Surface numbers occupy bits 20..24 of the BSP flags. The headless
   map loader has no client sound table, so keep the mapping here too. */
#include "probe.h"
#include "vehicle.h"
#include "collision.h"

const char *VehicleTerrain(SpWorld *world, const float at[3])
{
    static const char *names[] = {
        "default","bark","brick","carpet","cloth","concrete","dirt","flesh",
        "foliage","glass","grass","gravel","ice","metal","mud","paper",
        "plaster","rock","sand","snow","water","wood","asphalt"
    };
    float top[3] = {at[0],at[1],at[2]+48}, bottom[3] = {at[0],at[1],at[2]-64};
    vec3_t point = {0};
    trace_t hit;
    SpTrace(world,&hit,top,bottom,point,point,0x02810011);
    unsigned surface = ((unsigned)hit.surfaceFlags>>20)&31;
    if (hit.startsolid || hit.fraction >= 1 || surface >= sizeof(names)/sizeof(*names)) return names[0];
    return names[surface];
}
