/* A recording is data for the normal movement and menu handlers. Never
   take an engine weapon ID, user command pointer or console text from disk. */
#include "probe.h"
#include "save_input.h"
#include <string.h>

enum { RECORD_BYTES = 32 + 2*SP_SOUNDS, MAX_TICKS = 72000, LOCAL_BUTTONS = 0x317d5 };

static int Valid(const SpLocalInput *record)
{
    const SpInput *in = &record->input;
    return in->forward >= -127 && in->forward <= 127 && in->right >= -127 && in->right <= 127 &&
           !(in->buttons & ~LOCAL_BUTTONS) && (unsigned)in->use <= 1 &&
           /* A vehicle start may express a small negative pitch as 359.x.
              Preserve its exact bits for the first movement command. */
           isfinite(in->pitch) && fabsf(in->pitch) <= 360 &&
           isfinite(in->yaw) && fabsf(in->yaw) <= 1000000 &&
           (unsigned)record->selected < SP_WEAPONS && (unsigned)record->reply <= 4 &&
           (unsigned)record->committed <= 2;
}

SpResult SpRecordInput(SpBuffer *journal, unsigned tick, const SpLocalInput *record)
{
    if (!tick || tick > MAX_TICKS || journal->size != (tick-1)*RECORD_BYTES || !Valid(record))
        return SP_DAMAGED;
    const SpInput *in = &record->input;
    SpNumber(journal, in->forward);
    SpNumber(journal, in->right);
    SpNumber(journal, in->buttons);
    SpNumber(journal, in->use);
    SpWords(journal, &in->pitch, 1);
    SpWords(journal, &in->yaw, 1);
    SpNumber(journal, record->selected);
    SpNumber(journal, record->reply | record->committed << 8);
    for (unsigned i = 0; i < SP_SOUNDS; i += 2)
        SpNumber(journal, record->soundTicks[i] | (uint32_t)record->soundTicks[i+1] << 16);
    return journal->failed ? SP_IO : SP_OK;
}

SpResult SpReadInput(const SpBuffer *journal, unsigned tick, SpLocalInput *out)
{
    if (!tick || tick > MAX_TICKS || journal->failed || journal->size % RECORD_BYTES ||
        journal->size > MAX_TICKS * RECORD_BYTES || journal->size < tick*RECORD_BYTES)
        return SP_DAMAGED;
    const unsigned char *p = journal->data + (tick-1)*RECORD_BYTES;
    uint32_t pitch = SpWord(p+16), yaw = SpWord(p+20), actions = SpWord(p+28);
    SpLocalInput local = {
        .input = {.forward = (int32_t)SpWord(p), .right = (int32_t)SpWord(p+4),
                  .buttons = SpWord(p+8), .use = SpWord(p+12)},
        .selected = SpWord(p+24), .reply = actions & 255, .committed = actions >> 8
    };
    memcpy(&local.input.pitch, &pitch, 4);
    memcpy(&local.input.yaw, &yaw, 4);
    for (unsigned i = 0; i < SP_SOUNDS; i += 2) {
        uint32_t pair = SpWord(p+32+2*i);
        local.soundTicks[i] = pair & 65535;
        local.soundTicks[i+1] = pair >> 16;
    }
    if (!Valid(&local))
        return SP_DAMAGED;
    *out = local;
    return SP_OK;
}

SpResult SpCheckInputs(const SpSave *save)
{
    if (save->state.failed || save->state.size < 4 || save->inputs.failed)
        return SP_DAMAGED;
    unsigned ticks = SpWord(save->state.data);
    if (ticks > MAX_TICKS || save->inputs.size != ticks*RECORD_BYTES)
        return SP_DAMAGED;
    SpLocalInput scratch;
    for (unsigned i = 1; i <= ticks; ++i)
        if (SpReadInput(&save->inputs, i, &scratch) != SP_OK)
            return SP_DAMAGED;
    return SP_OK;
}
