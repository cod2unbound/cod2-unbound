#if !COD2_CAMPAIGN
#error Configure the separate campaign build with COD2_CAMPAIGN=ON
#endif
#include "common_types.h"
#include <math.h>
#include <stdlib.h>

typedef struct {
    vec3_t feet;
    float yaw;
} Player;

typedef struct {
    int pixels;
    unsigned int hash;
} Frame;

Frame Draw(const dheader_t *map, const Player *player, int show);
