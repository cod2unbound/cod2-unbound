/* Invoked by the loopback relay on the player's Mac. */
#include "../../src/PC/qcommon/cod2x.h"
#include <stdio.h>

int main(void)
{
    char identity[33];
    if (!Cod2x_ReadMachineHwid(identity))
        return 1;
    return puts(identity) < 0;
}
