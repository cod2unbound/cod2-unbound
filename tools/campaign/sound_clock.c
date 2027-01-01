/* Keep channel delays and replacement priorities on the mixer's clock. */
#define Sys_Milliseconds SpSoundMilliseconds
#include "PC/snd.c"
#undef Sys_Milliseconds

extern struct clientStatic_t cls;
extern int Sys_Milliseconds(void), SpSeededDrive(void);

int SpSoundMilliseconds(void)
{
    return SpSeededDrive() ? cls.realtime : Sys_Milliseconds();
}
