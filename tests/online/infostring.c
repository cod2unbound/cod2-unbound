#include "common_types.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void Com_Error(int code, const char *format, ...)
{
    (void)code;
    (void)format;
    abort();
}
extern void Info_RemoveKey(char *, const char *);
extern void Info_RemoveKey_Big(char *, const char *);
extern void Info_SetValueForKey_Big(char *, const char *, const char *);
extern char *Info_ValueForKey(const char *, const char *);
extern char *Dvar_InfoString_Big(int);
extern void MSG_WriteBigString(msg_t *, const char *);
extern char *MSG_ReadBigString(msg_t *);
void Com_Printf(const char *format, ...) { (void)format; }
const dvar_t *sortedDvars;
const char *Dvar_DisplayableValue(const dvar_t *var) { return var->current.string; }

/* The four lists in config string 1 go to the client as a single big string. */
static void CheckMaps(void)
{
    char loaded[2048] = "", sums[1024] = "", names[1024] = "", refs[1024] = "";
    byte wire[8192];
    dvar_t fields[] = {
        { .name = "sv_iwdNames", .current.string = loaded },
        { .name = "sv_iwds", .current.string = sums },
        { .name = "sv_pure", .current.string = "1" },
        { .name = "sv_referencedIwdNames", .current.string = names },
        { .name = "sv_referencedIwds", .current.string = refs },
        { .name = "sv_serverid", .current.string = "1234" }
    };
    for (size_t i = 0; i < sizeof(fields) / sizeof(fields[0]); ++i) {
        fields[i].flags = 8;
        fields[i].next = i + 1 < sizeof(fields) / sizeof(fields[0]) ? fields + i + 1 : NULL;
    }
    sortedDvars = fields;
    for (int i = 0; i < 16; ++i) {
        sprintf(loaded + strlen(loaded), "main/iw_%02d ", i);
        sprintf(sums + strlen(sums), "%d ", 1000000000 + i);
    }
    for (int maps = 1; maps <= 10; ++maps) {
        char name[64], sum[16];
        sprintf(name, "main/mp_custom_countryside_%02d ", maps);
        sprintf(sum, "%d ", -1000000000 - maps);
        strcat(loaded, name);
        strcat(names, name);
        strcat(sums, sum);
        strcat(refs, sum);
        const char *info = Dvar_InfoString_Big(8);
        msg_t msg = { .data = wire, .maxsize = sizeof(wire) };
        MSG_WriteBigString(&msg, info);
        const char *received = MSG_ReadBigString(&msg);
        assert(!msg.overflowed && msg.cursize == msg.readcount && !strcmp(info, received));
        fprintf(stderr, "%d maps, %zu bytes\n", maps, strlen(info));
        for (const dvar_t *field = sortedDvars; field; field = field->next)
            assert(!strcmp(Info_ValueForKey(received, field->name), field->current.string));
    }
    sortedDvars = NULL;
    assert(strlen(Dvar_InfoString_Big(8)) == 0);
    const int sizes[] = {1024, 1025, 8191, 8192};
    for (size_t i = 0; i < sizeof(sizes) / sizeof(sizes[0]); ++i) {
        int size = sizes[i];
        char text[8192] = "", value[8192];
        memset(value, 'a', size - 3);
        value[size - 3] = 0;
        Info_SetValueForKey_Big(text, "k", value);
        assert(strlen(text) == (size == 8192 ? 0u : (unsigned)size));
    }
}
static void CheckRemovals(void (*removeKey)(char *, const char *))
{
    char info[1024] = "\\protocol\\118\\name\\macport-test\\snaps\\40\\cl_maxpackets\\125";
    removeKey(info, "protocol");
    assert(!strcmp(info, "\\name\\macport-test\\snaps\\40\\cl_maxpackets\\125"));
    removeKey(info, "snaps");
    assert(!strcmp(info, "\\name\\macport-test\\cl_maxpackets\\125"));
    removeKey(info, "absent");
    assert(!strcmp(info, "\\name\\macport-test\\cl_maxpackets\\125"));
    removeKey(info, "cl_maxpackets");
    assert(!strcmp(info, "\\name\\macport-test"));
    removeKey(info, "name");
    assert(!info[0]);
}
int main(void)
{
    CheckMaps();
    CheckRemovals(Info_RemoveKey);
    CheckRemovals(Info_RemoveKey_Big);
    puts("online: overlapping userinfo removals passed");
    return 0;
}
