/* Material registration controls the order of equal-key world surfaces. */
#include "common_types.h"
#include <assert.h>
#include <stdlib.h>
#include <string.h>

extern MaterialHandle Material_Register(const char *name, int imageTrack);
extern MaterialHandle Material_Duplicate(MaterialHandle source, const char *name);
static r_globals_t globals;
r_global_permanent_t rgp;
void *imp_rg = &globals;
void *imp_rgp = &rgp;
refimport_t ri;

static void *allocate(int size) { return calloc(1, size); }
int R_HashAssetName(const char *name) { return 7; }
void R_Error(int level, const char *format, ...) { abort(); }

void hunk_guard_check(const char *where) {}
void Com_Printf(const char *format, ...) {}

static Material gradient, compass;
static unsigned compassLoads;
Material *Material_Load(const char *name, int imageTrack)
{
    if (!strcmp(name, "objectiveA")) {
        ++compassLoads;
        compass.info.name = "objectivea";
        return &compass;
    }
    return !strcmp(name, "ui/gradient") ? &gradient : NULL;
}

static void check_missing_image_name(void)
{
    Material fallback = {0};
    fallback.info.name = "$default";
    fallback.info.sortKey = 3;
    gradient.info.name = "ui/gradient";
    gradient.info.sortKey = 27;
    rgp.defaultMaterial = &fallback;

    /* Loading the extensionless asset here would insert an extra sort entry. */
    MaterialHandle missing = Material_Register("ui/gradient.tga", 7);
    assert(rgp.materialCount == 1);
    assert(missing->info.sortKey == fallback.info.sortKey);
    assert(!strcmp(missing->info.name, "ui/gradient.tga"));
    assert(Material_Register("ui/gradient.tga", 7) == missing);
    assert(Material_Register("ui/gradient", 7) == &gradient);
    assert(rgp.materialCount == 2);
    assert(rgp.sortedMaterials[0] == missing && rgp.sortedMaterials[1] == &gradient);
    free((void *)missing);
}

static void check_compass_registration(void)
{
    /* A script can request the same icon every frame from a temporary buffer. */
    char key[] = "objectiveA";
    MaterialHandle icon = Material_Register(key, 7);
    key[0] = 'x';
    assert(icon == &compass);
    assert(Material_Register("objectiveA", 7) == icon);
    assert(compassLoads == 1 && rgp.materialCount == 1);
    assert(!strcmp(icon->info.name, "objectiveA"));
    free((void *)icon->info.name);
}

static void check_level_briefing(void)
{
    Material source = {0};
    source.info.name = "$default";
    MaterialHandle handle = Material_Duplicate(&source, "$levelbriefing");
    const Material *entry = handle;
    const char *registered = entry->info.name;
    source.info.name = "loadscreen_map";
    source.info.sortKey = 12;
    rgp.materialLoaded = 0;
    assert(Material_Duplicate(&source, "$levelbriefing") == handle);
    assert(entry->info.name == registered && !strcmp(registered, "$levelbriefing"));
    assert(entry->info.sortKey == 12 && rgp.materialLoaded);
    assert(Material_Duplicate(&source, "$levelbriefing") == handle);
    assert(rgp.materialCount == 1 && globals.materialHashTable[7] == entry);
    free((void *)handle);
}

int main(void)
{
    ri.Hunk_AllocInternal = allocate;
    check_level_briefing();
    memset(&rgp, 0, sizeof rgp);
    memset(&globals, 0, sizeof globals);
    check_missing_image_name();
    memset(&rgp, 0, sizeof rgp);
    memset(&globals, 0, sizeof globals);
    check_compass_registration();
    return 0;
}
