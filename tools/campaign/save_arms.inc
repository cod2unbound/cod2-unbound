/* Capture logical projectile and inventory IDs only. The renderer owns the
   rigs, materials and transient impact tables and rebuilds them locally. */
#include "save_state.h"

void SpCaptureArms(SpBuffer *out)
{
    if (arms.pending > sizeof(arms.burstsThisTick)/sizeof(arms.burstsThisTick[0])) {
        out->failed = 1;
        return;
    }
    for (unsigned i = 0; i < sizeof(arms.grenades)/sizeof(arms.grenades[0]); ++i)
        SpFields(out, arms.grenades+i, spProjectileFields, NULL);
    SpNumber(out, arms.pending);
    for (unsigned i = 0; i < arms.pending; ++i)
        SpFields(out, arms.burstsThisTick+i, spProjectileFields, NULL);
    SpNumber(out, arms.shots);
    /* Only a renderer counts bullet marks. The same shots must replay headless. */
    SpNumber(out, arms.throws);
    SpNumber(out, arms.bursts);
    SpNumber(out, arms.aimed);
    SpNumber(out, arms.reloaded);
}
