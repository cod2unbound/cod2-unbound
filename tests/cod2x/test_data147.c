#include "PC/qcommon/cod2x_data147.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static void check(int channel, int expected, const char *text)
{
    int version;
    assert(!strcmp(CL_Cod2xDataText(channel, &version), text));
    assert(version == expected);
}

static Cod2xDataState checkpoint;
static char baseline[12][1024];
static int commands;

static void keep(const char *command, void *unused)
{
    (void)unused;
    assert(commands < 12 && strlen(command) < sizeof(*baseline));
    strcpy(baseline[commands++], command);
}

int main(void)
{
    float rgb[3];
    char packet[1024];
    CL_Cod2xDataReset();
    check(-1, 0, "");
    assert(!CL_Cod2xDataReceive("S 0 0 1 0 2 AB"));
    assert(CL_Cod2xDataReceive("S 2 0 1 0 1 a$BF"));
    check(2, 1, "aaaaaa");
    check(0, 0, "");
    assert(!CL_Cod2xDataReceive("S 0 0 2 1 2 X"));
    assert(CL_Cod2xDataReceive("S 0 0 1 1 2 C"));
    check(0, 1, "ABC");
    assert(CL_Cod2xDataReceive("S 0 1 2 0 1 $ADx"));
    check(0, 2, "ABCx");
    const char *invalid[] = {
        "", "S", "S 0 0 3 0 0", "S 19 0 3 0 1", "S 0 1 3 0 1 old", "S 0 2 2 0 1 stale",
        "S 0 2 3 0 46 a", "S 0 2 3 1 2 b", "S 0 2 3 0 1 $", "S 0 2 3 0 1 $B4",
        "S 0 2 3 0 1 $A___f", "S 0 2 3 0 1 $______A", "S 0 2 3 0 1 $!D",
        "S 0 2147483648 3 0 1 a", "S 0 0 3 0 1 $AC"
    };
    for (unsigned i = 0; i < sizeof(invalid)/sizeof(*invalid); ++i) {
        assert(!CL_Cod2xDataReceive(invalid[i]));
        check(0, 2, "ABCx");
    }
    snprintf(packet, sizeof(packet), "S 0 0 3 0 1 %0901d", 0);
    assert(!CL_Cod2xDataReceive(packet));
    for (int i = 0; i < 45; ++i) {
        snprintf(packet, sizeof(packet), "S 0 0 3 %d 45 %0900d", i, 0);
        assert(!CL_Cod2xDataReceive(packet));
    }
    check(0, 2, "ABCx");
    assert(CL_Cod2xDataReceive("S 7 0 1 0 1 2.00ff00,5.FF0000,7.abcdef0,64.000000,8.g00000"));
    assert(CL_Cod2xPlayerColor(2, rgb) && !rgb[0] && rgb[1] == 1 && !rgb[2]);
    assert(CL_Cod2xPlayerColor(5, rgb) && rgb[0] == 1 && !rgb[1] && !rgb[2]);
    assert(!CL_Cod2xPlayerColor(7, rgb) && !CL_Cod2xPlayerColor(8, rgb));
    assert(!CL_Cod2xPlayerColor(64, rgb) && !CL_Cod2xPlayerColor(-1, rgb));
    assert(!CL_Cod2xDataReceive("S 0 2 3 0 3 $"));
    assert(!CL_Cod2xDataReceive("S 0 2 3 1 3 AE"));
    CL_Cod2xDataSave(&checkpoint);
    CL_Cod2xDataEmit(keep, NULL);
    assert(commands == 5);
    CL_Cod2xDataReset();
    for (int i = 0; i < commands; ++i)
        CL_Cod2xDataReceive(baseline[i]);
    check(0, 2, "ABCx");
    assert(CL_Cod2xDataReceive("S 0 2 3 2 3 y"));
    check(0, 3, "ABCxy");
    assert(CL_Cod2xPlayerColor(2, rgb));
    assert(CL_Cod2xDataReceive("S 7 0 2 0 1 "));
    assert(!CL_Cod2xPlayerColor(5, rgb));
    CL_Cod2xDataRestore(&checkpoint);
    assert(CL_Cod2xPlayerColor(5, rgb));
    check(0, 2, "ABCx");
    assert(CL_Cod2xDataReceive("S 0 2 3 2 3 z"));
    check(0, 3, "ABCxz");
    CL_Cod2xDataReset();
    check(0, 0, "");
    puts("Revision 7 channel assembly, delta, bounds and player colours passed");
    return 0;
}
