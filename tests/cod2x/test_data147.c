#include "PC/qcommon/cod2x_data147.h"
#include "PC/qcommon/cod2x_fields147.h"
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

typedef unsigned char byte;
enum { COD2X_SCRIPT_CLIENTS = 2, SV_CMD_RELIABLE = 1 };
typedef struct { int reliableSequence, reliableAcknowledge; } client_t;
static void SV_SendServerCommand(client_t *client, int type, const char *format, ...)
{
    char command[1024];
    va_list args;
    va_start(args, format);
    int n = vsnprintf(command, sizeof(command), format, args);
    va_end(args);
    assert(n > 0 && n < 1024 && type == SV_CMD_RELIABLE);
    ++client->reliableSequence;
    CL_Cod2xDataReceive(command);
}
#include "PC/server_mp/sv_cod2x_data147.inc"

static void roundTrip(void)
{
    client_t client = {0};
    char text[COD2X_DATA_LIMIT+2];
    CL_Cod2xDataReset();
    memset(text, 'b', sizeof(text)-1);
    text[sizeof(text)-1] = 0;
    assert(!SV_Cod2xPublish(0, 3, text));
    text[COD2X_DATA_LIMIT] = 0;
    assert(SV_Cod2xPublish(0, 3, text));
    SV_DataFlush(0, &client);
    SV_DataFlush(0, &client);
    assert(client.reliableSequence == 4);
    check(3, 0, "");
    for (int i = 0; i < 11; ++i) {
        client.reliableAcknowledge = client.reliableSequence;
        SV_DataFlush(0, &client);
    }
    assert(client.reliableSequence == 45);
    check(3, 1, text);
    int length = COD2X_DATA_LIMIT;
    for (int i = 0; i < 300; ++i) {
        int at = (i*1193)%(length-16);
        int delta = i%2 ? 3 : -4;
        memmove(text+at+4+delta, text+at+4, length-at-3);
        length += delta;
        text[at] = 'A'+(i%26);
        assert(SV_Cod2xPublish(0, 3, text));
        client.reliableAcknowledge = client.reliableSequence;
        SV_DataFlush(0, &client);
        assert(client.reliableSequence == i+46);
        assert(!strcmp(CL_Cod2xDataText(3, NULL), text));
    }
    /* The receiver keeps the last value on a fast restart, but not a fresh gamestate. */
    SV_ClearData(0);
    SV_ClearData(0);
    assert(SV_Cod2xPublish(0, 3, ""));
    client.reliableAcknowledge = client.reliableSequence;
    SV_DataFlush(0, &client);
    assert(!*CL_Cod2xDataText(3, NULL));
    int sent = client.reliableSequence;
    SV_Cod2xNewGamestate(0);
    CL_Cod2xDataReset();
    assert(SV_Cod2xPublish(0, 3, ""));
    client.reliableAcknowledge = sent;
    SV_DataFlush(0, &client);
    assert(client.reliableSequence == sent);
}

int main(void)
{
    roundTrip();
    CL_Cod2xDataReset();
    char icon[64];
    memset(icon, 'x', 54);
    icon[54] = 0;
    assert(!CL_Cod2xAllowIcon(icon) && !CL_Cod2xAllowIcon(""));
    icon[53] = 0;
    assert(CL_Cod2xAllowIcon(icon));
    for (int i = 1; i < 256; ++i) {
        snprintf(icon, sizeof(icon), "icon_%d", i);
        assert(CL_Cod2xAllowIcon(icon) && CL_Cod2xAllowIcon(icon));
    }
    CL_Cod2xDataRestore(&checkpoint);
    assert(!CL_Cod2xAllowIcon("too_many") && CL_Cod2xAllowIcon("icon_1"));
    CL_Cod2xDataReset();
    assert(CL_Cod2xAllowIcon("new_map"));
    Cod2xFields fields;
    FieldsClear(&fields);
    FieldsPrint(&fields, "%d|", 1);
    FieldsText(&fields, "\x14" "name #$ +,;:|%/\\~é");
    assert(!fields.failed && !strcmp(fields.text, "1|~14name+#~24+~2b~2c~3b~3a~7c~25~2f~5c~7e~c3~a9"));
    char decoded[64];
    assert(FieldDecode(fields.text+2, decoded, sizeof(decoded)) && !strcmp(decoded, "\x14" "name #$ +,;:|%/\\~é"));
    assert(!FieldDecode("~00", decoded, sizeof(decoded)) && !FieldDecode("~4", decoded, sizeof(decoded)));
    assert(!FieldDecode("test", decoded, 4));
    fields.length = COD2X_DATA_LIMIT-1;
    FieldsText(&fields, ";");
    assert(fields.failed);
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
