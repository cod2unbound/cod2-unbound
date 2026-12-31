#include "probe.h"
#include "save_input.h"
#include "trace_counts.h"
#undef NDEBUG
#include <assert.h>
#include <stdio.h>
#include <string.h>

/* Exercise the native capture without a renderer or a game archive. */
static struct {
    SpProjectile grenades[1], burstsThisTick[1];
    unsigned pending, shots, marks, throws, bursts, aimed, reloaded;
} arms;
static const SpField spProjectileFields[] = {SP_FIELD(SpProjectile, until, "u32"), {0}};
#include "save_arms.inc"

static void CheckWeaponReplay(void)
{
    SpBuffer silent = {0}, drawn = {0};
    arms.shots = 10;
    SpCaptureArms(&silent);
    arms.marks = 2;
    SpCaptureArms(&drawn);
    assert(!silent.failed && !drawn.failed && silent.size && silent.size == drawn.size);
    assert(!memcmp(silent.data, drawn.data, silent.size));
    drawn.size = 0;
    arms.shots++;
    SpCaptureArms(&drawn);
    assert(!drawn.failed && drawn.size == silent.size && memcmp(silent.data, drawn.data, silent.size));
    SpClear(&silent);
    SpClear(&drawn);
}

static void CheckTraceReset(void)
{
    unsigned short partitions[] = {1,32768,65535,17};
    int edges[] = {1,65536,18}, verts[] = {1,19};
    clipMap_t map = {.partitionCount=3,.edgeCount=2,.vertCount=1};
    TraceCheckCount counts = {.global=65537,.partitions=partitions,.edges=edges,.verts=verts};
    SpClearTraceCounts(&counts,&map);
    assert(!counts.global && !counts.partitions[0] && !counts.partitions[1] && !counts.partitions[2]);
    assert(!counts.edges[0] && !counts.edges[1] && !counts.verts[0]);
    assert(partitions[3] == 17 && edges[2] == 18 && verts[1] == 19);
    SpClearTraceCounts(&(TraceCheckCount){0},&(clipMap_t){0});
}

int main(void)
{
    CheckTraceReset();
    CheckWeaponReplay();
    SpSave save = {0};
    SpLocalInput record = {.input = {.forward = -127, .right = 127, .use = 1,
        .buttons = 0x11005, .pitch = -83.5f, .yaw = 602.125f, .weapon = 57, .offhand = 19},
        .selected = 14, .reply = 2, .committed = 1}, out = {0};
    record.soundTicks[0] = 15;
    record.soundTicks[SP_SOUNDS-1] = 450;
    SpNumber(&save.state, 2);
    assert(SpRecordInput(&save.inputs, 2, &record) == SP_DAMAGED);
    assert(SpRecordInput(&save.inputs, 1, &record) == SP_OK);
    assert(SpCheckInputs(&save) == SP_DAMAGED);
    record.input.pitch = NAN;
    assert(SpRecordInput(&save.inputs, 2, &record) == SP_DAMAGED);
    record.input.pitch = 361;
    assert(SpRecordInput(&save.inputs, 2, &record) == SP_DAMAGED);
    record.input.pitch = 359.915f;
    record.input.buttons |= 2;
    assert(SpRecordInput(&save.inputs, 2, &record) == SP_DAMAGED);
    record.input.buttons &= ~2;
    record.input.buttons |= 0x4000;
    assert(SpRecordInput(&save.inputs, 2, &record) == SP_OK);
    assert(SpCheckInputs(&save) == SP_OK);
    assert(SpReadInput(&save.inputs, 2, &out) == SP_OK && out.input.pitch == 359.915f);
    assert(out.input.buttons == record.input.buttons);
    assert(SpReadInput(&save.inputs, 1, &out) == SP_OK);
    assert(out.input.forward == -127 && out.input.right == 127 && out.input.use == 1);
    assert(out.input.pitch == -83.5f && out.input.yaw == 602.125f);
    assert(out.input.buttons == 0x11005 && out.committed && out.reply == 2 && out.selected == 14);
    assert(!out.input.weapon && !out.input.offhand);
    assert(out.soundTicks[0] == 15 && !out.soundTicks[1] && out.soundTicks[SP_SOUNDS-1] == 450);
    for (unsigned i = 0; i < 32; i += 4) {
        unsigned char previous[4];
        memcpy(previous, save.inputs.data+i, 4);
        memset(save.inputs.data+i, 255, 4);
        if (i != 0 && i != 4) {
            assert(SpCheckInputs(&save) == SP_DAMAGED);
            assert(SpReadInput(&save.inputs, 1, &out) == SP_DAMAGED && out.input.pitch == -83.5f);
        }
        memcpy(save.inputs.data+i, previous, 4);
    }
    save.inputs.size--;
    assert(SpCheckInputs(&save) == SP_DAMAGED);
    SpDiscard(&save);
    puts("PASS native control recording, menu replies, bounds and invalid command rejection");
}
