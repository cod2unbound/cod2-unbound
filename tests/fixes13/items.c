#include "common_types.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static char configString[0x401];
static int itemCount = 16;
void *imp_bg_numItems = &itemCount;
static int registeredItems[16];
static int registrationCount;

const char *CL_GetConfigString(int index)
{
    assert(index == 8);
    return configString;
}

void CG_RegisterItemVisuals(int itemNum)
{
    assert(registrationCount < 16);
    registeredItems[registrationCount++] = itemNum;
}

void Com_Error(errorParm_t code, const char *fmt, ...)
{
    fprintf(stderr, "unexpected error %d: %s\n", code, fmt);
    abort();
}

#include "items_source.h"

static void reset_config(size_t length)
{
    assert(length < sizeof(configString));
    memset(configString, '0', length);
    configString[length] = '\0';
    registrationCount = 0;
}

static void check_valid(size_t length)
{
    static const int expected[] = {1, 3, 4, 6, 10, 11};

    reset_config(length);
    memcpy(configString, "a5c0", 4);
    CG_RegisterItems();
    assert(registrationCount == 6);
    assert(memcmp(registeredItems, expected, sizeof(expected)) == 0);
}

int main(void)
{
    reset_config(0);
    CG_RegisterItems();
    assert(registrationCount == 0);

    check_valid(4);
    check_valid(0x107);
    check_valid(0x108);
    check_valid(0x109);
    check_valid(0x400);
    puts("PASS item masks: empty, ordinary, full and clipped masks register the expected items");
    return 0;
}
