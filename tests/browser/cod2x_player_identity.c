/* A browser player's CoD2x identity: the test vector shared with the relay, and its value at each
 * connection.
 * Run with emcc -O2 -UNDEBUG -DWEB_BUILD=1 -DCOD2_CODX=1 -w -Isrc -Isrc/headers -Isrc/PC/qcommon
 * -Isrc/web/seams -I. tests/browser/cod2x_player_identity.c -sERROR_ON_UNDEFINED_SYMBOLS=0
 * -o identity.js && node identity.js */
#include "tools/shadergen/sha256.c"
#include "web/cod2x_player_identity.c"
#include "PC/qcommon/cod2x_runtime.c"
#include <assert.h>

/* Made up. tests/browser/cod2x_player_identity.json has the same vector. */
#define KEY "BROWSERTESTKEY01"
#define LONG_ID "c0d2eb0fd98fd50f737754508f0e6a21"
#define SHORT_ID 1001577849

char cl_cdkey[52] = "                ";
static dvar_t revision, identity, shortIdentity;
static char helper[33];
int Cod2x_ReadMachineHwid(char id[33])
{
    strcpy(id, helper);
    return id[0] != 0;
}
const dvar_t *Dvar_RegisterInt(const char *name, int value, int min, int max, unsigned short flags)
{
    assert(!strcmp(name, "cl_hwid") && flags == 0x12);
    return &shortIdentity;
}
void Dvar_SetInt(const dvar_t *var, int value) { ((dvar_t *)var)->current.integer = value; }
void Dvar_SetString(const dvar_t *var, const char *value) { ((dvar_t *)var)->current.string = value; }

static void refused(const char *key)
{
    char id[33] = "left over";
    int number = 5;
    assert(!Cod2x_WebPlayerIdentity(key, id, &number) && !id[0] && !number);
}

static void connects(const char *key, const char *id, int number)
{
    strcpy(cl_cdkey, key);
    Cod2x_PrepareConnect();
    assert(!strcmp(identity.current.string, id) && shortIdentity.current.integer == number);
}

int main(void)
{
    char id[33];
    int number;
    assert(Cod2x_WebPlayerIdentity(KEY, id, &number));
    if (strcmp(id, LONG_ID) || number != SHORT_ID) {
        printf("%s %d\n", id, number);
        assert(!"the shared vector");
    }
    assert(strlen(id) == 32 && !strncmp(id, "c0d2eb", 6) && number > 0);

    refused(NULL);
    refused("");
    refused("                ");
    refused("BROWSERTESTKEY0");
    refused("BROWSERTESTKEY012");
    refused("BROWSERTESTKEY0\\");
    refused("BROWSERTESTKEY0\xc4");

    cod2x_revision = &revision;
    cod2x_identity = &identity;
    connects("                ", "", 0);
    connects(KEY, LONG_ID, SHORT_ID);
    connects("browsertestkey01", LONG_ID, SHORT_ID);
    connects("BROW SERT ESTK EY01", LONG_ID, SHORT_ID);
    /* Another key is another player, and a server cannot keep a value of its own. */
    Dvar_SetString(&identity, "0123456789abcdef0123456789abcdef");
    strcpy(cl_cdkey, "BROWSERTESTKEY02");
    Cod2x_PrepareConnect();
    assert(strcmp(identity.current.string, LONG_ID) && strlen(identity.current.string) == 32);
    /* The local relay's helper stays in charge. */
    strcpy(helper, "0123456789abcdef0123456789abcdef");
    connects(KEY, helper, 0);

    printf("CoD2x browser identity: pass\n");
    return 0;
}
