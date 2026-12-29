#include "probe.h"
#include "mission.h"

extern void AnglesToAxis(const float *, vec3_t *);
extern void MatrixMultiply43(const float (*)[3], const float (*)[3], float (*)[3]);

/* The weapon is a second model, parented to the actor's current hand.
   Compose both bind transforms before applying the world pose. */
int CallsTag(const SpEntity *e, const SpCastMember *a, const char *model,
             const char *tag, vec3_t *out)
{
    const vec3_t *local = MissionFindTag(model,tag);
    vec3_t base[4], joined[4];
    if (!local && a && a->id.generation == e->pose.id.generation && a->weapon) {
        const vec3_t *hand = MissionFindTag(model,a->weaponTag);
        const vec3_t *gun = MissionFindTag(a->weapon,tag);
        if (hand && gun) {
            MatrixMultiply43(gun,hand,joined);
            local = joined;
        }
    }
    if (!local) {
        if (getenv("COD2_CAMPAIGN_TRACE"))
            fprintf(stderr,"tag %u %s %s %s %s\n",e->pose.id.slot,model ? model : "-",tag,
                    a && a->weapon ? a->weapon : "-",a && a->weaponTag ? a->weaponTag : "-");
        return 0;
    }
    AnglesToAxis(e->pose.angles,base);
    memcpy(base[3],e->pose.origin,sizeof(vec3_t));
    MatrixMultiply43(local,base,out);
    return 1;
}
