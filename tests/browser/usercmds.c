#include "common_types.h"
#include <assert.h>
#include <stdio.h>

extern unsigned int kbitmask[33];
extern void MSG_WriteDeltaUsercmdKey(msg_t *, int, usercmd_t *, usercmd_t *);
extern void MSG_ReadDeltaUsercmdKey(msg_t *, int, usercmd_t *, usercmd_t *);

/* Successive commands in a single packet can change slots or buttons even
 * when the time delta fits in a byte. Check the first change and the release. */
static void roundtrip(int delta, int key, int slot, int buttons)
{
    usercmd_t base = {0}, changed, released, first, second;
    byte wire[256] = {0};
    msg_t msg = {0};
    msg.data = wire;
    msg.maxsize = sizeof(wire);
    base.serverTime = 1000;
    base.weapon = 11;
    changed = base;
    changed.serverTime += delta;
    changed.weapon = slot;
    changed.buttons = buttons;
    released = base;
    released.serverTime = changed.serverTime + 50;

    MSG_WriteDeltaUsercmdKey(&msg, key, &base, &changed);
    MSG_WriteDeltaUsercmdKey(&msg, key, &changed, &released);
    assert(!msg.overflowed);
    msg.bit = msg.readcount = 0;
    MSG_ReadDeltaUsercmdKey(&msg, key, &base, &first);
    MSG_ReadDeltaUsercmdKey(&msg, key, &first, &second);
    assert(!msg.overflowed);
    assert(first.serverTime == changed.serverTime && second.serverTime == released.serverTime);
    assert(first.weapon == slot);
    assert(first.buttons == buttons);
    assert(second.weapon == base.weapon && second.buttons == 0);
}

int main(void)
{
    const int deltas[] = {3, 50, 255, 256};
    for (unsigned i = 0; i < sizeof(deltas) / sizeof(*deltas); ++i) {
        for (int key = 0x40000; key <= 0x40001; ++key) {
            roundtrip(deltas[i], key, 5, 0);
            roundtrip(deltas[i], key, 11, 1024);
            roundtrip(deltas[i], key, 5, 0x80);
            roundtrip(deltas[i], key, 11, 1);
        }
    }
    for (int i = 0; i < 32; ++i)
        assert(kbitmask[i] == (1u << i) - 1);
    assert(kbitmask[32] == ~0u);
    puts("PASS browser user command transitions and bit masks");
    return 0;
}
