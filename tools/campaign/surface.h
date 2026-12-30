#ifndef CAMPAIGN_SURFACE_H
#define CAMPAIGN_SURFACE_H

/* Bits 20..24 of a BSP trace identify the material. The probe has no
   client sound table, so both script queries use this mapping. */
static inline const char *SpSurfaceName(unsigned surface)
{
    static const char *names[] = {
        "default","bark","brick","carpet","cloth","concrete","dirt","flesh",
        "foliage","glass","grass","gravel","ice","metal","mud","paper",
        "plaster","rock","sand","snow","water","wood","asphalt"
    };
    return surface < sizeof(names)/sizeof(*names) ? names[surface] : names[0];
}

#endif
