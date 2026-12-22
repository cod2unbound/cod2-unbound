/* Prints the three hardware values the game keeps in a loadout, in the words its config writer uses:
 * the engine's own readers, then dvar.c's "%g" for the processor's float and "%i" for the memory. */
#include <stdio.h>
#include <stdlib.h>

double Sys_CpuGHz(void);
int Sys_SystemMemoryMB(void);
void Sys_DetectVideoCard(int descLimit, char *description);

int main(void)
{
    char card[512];
    Sys_DetectVideoCard(sizeof(card), card);
    printf("%g\n%i\n%s\n", (float)Sys_CpuGHz(), Sys_SystemMemoryMB(), card);
    return 0;
}
