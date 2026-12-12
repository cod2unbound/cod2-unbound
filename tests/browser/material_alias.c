/* A level briefing is registered before the map supplies its actual image. */
#include "common_types.h"
#include <assert.h>
#include <stdlib.h>
#include <string.h>

extern MaterialHandle Material_Duplicate(MaterialHandle source, const char *name);
static r_globals_t globals;
static r_global_permanent_t registry;
void *imp_rg = &globals;
void *imp_rgp = &registry;
refimport_t ri;

static void *allocate(int size) { return calloc(1, size); }
int R_HashAssetName(const char *name) { return 7; }
void R_Error(int level, const char *format, ...) { abort(); }

int main(void)
{
    Material source = {0};
    source.info.name = "$default";
    ri.Hunk_AllocInternal = allocate;
    MaterialHandle handle = Material_Duplicate(&source, "$levelbriefing");
    const Material *entry = handle;
    const char *registered = entry->info.name;
    source.info.name = "loadscreen_map";
    source.info.sortKey = 12;
    registry.materialLoaded = 0;
    assert(Material_Duplicate(&source, "$levelbriefing") == handle);
    assert(entry->info.name == registered && !strcmp(registered, "$levelbriefing"));
    assert(entry->info.sortKey == 12 && registry.materialLoaded);
    assert(Material_Duplicate(&source, "$levelbriefing") == handle);
    assert(registry.materialCount == 1 && globals.materialHashTable[7] == entry);
    free((void *)handle);
    return 0;
}
