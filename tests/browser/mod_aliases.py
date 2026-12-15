"""Check the names used to register server mod entries when a definition is absent."""
from pathlib import Path
import subprocess
import tempfile

root = Path(__file__).resolve().parents[2]
source = (root / 'src/PC/bgame/bg_weapons.c').read_text()
start = source.index('WeaponDef *BG_LoadWeaponDef(const char *folder, const char *name)\n{')
end = source.index('\n}', start) + 2

# The real loader allocates a fresh definition per read. Simulate a mod with
# two absent definitions and one supplied by its IWD.
fixture = r'''
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
typedef struct { const char *szInternalName; } WeaponDef;
static WeaponDef pool[8];
static int used;
static WeaponDef *BG_LoadWeaponDefInternal(const char *folder, const char *name)
{
    if (strcmp(name, "defaultweapon_mp") && strcmp(name, "provided_mp")) return NULL;
    WeaponDef *def = &pool[used++];
    def->szInternalName = name;
    return def;
}
#define Com_Error(...) abort()
#define I_stricmp strcasecmp
static void SetConfigString(char **dest, const char *value) { *dest = (char *)value; }
'''
check = r'''
int main(void)
{
    const char *names[] = {"defaultweapon_mp", "missing_a_mp", "provided_mp", "missing_b_mp"};
    WeaponDef *registered[4];
    for (int i = 0; i < 4; ++i)
        registered[i] = BG_LoadWeaponDef("mp", names[i]);
    for (int i = 0; i < 4; ++i) {
        if (!registered[i] || strcmp(registered[i]->szInternalName, names[i])) {
            fprintf(stderr, "entry %d lost server name %s\n", i + 1, names[i]);
            return 1;
        }
    }
    puts("PASS distinct names for the default, two missing entries and the provided entry");
}
'''
with tempfile.TemporaryDirectory() as tmp:
    exe = Path(tmp) / 'aliases'
    for native in (1, 0):
        print('Native branch' if native else 'Browser branch', flush=True)
        subprocess.run(['cc', '-std=c11', '-DCOD2_RECONCILED=1', f'-DCOD2_X64={native}',
                        '-x', 'c', '-', '-o', exe], input=fixture + source[start:end] + check,
                       text=True, check=True)
        subprocess.run([exe], check=True)
