/* A material can contain a different spelling of its name. Repeating
   a lookup with the script's spelling can load it again every frame.
   Keep the returned handle only for this renderer registration. */
enum { HUD_MATERIALS = 128 };
typedef struct {
    char name[128];
    int track;
    MaterialHandle handle;
} HudMaterial;

static HudMaterial hudMaterials[HUD_MATERIALS];
static unsigned hudMaterialCount;

static void ClearHudMaterials(void)
{
    hudMaterialCount = 0;
}

MaterialHandle SpHudMaterial(const char *name, int track)
{
    if (!name || !*name) return CL_RegisterMaterial(name,track);
    for (unsigned i = 0; i < hudMaterialCount; ++i) {
        const HudMaterial *m = hudMaterials+i;
        if (m->track == track && !strcmp(m->name,name)) return m->handle;
    }
    MaterialHandle handle = CL_RegisterMaterial(name,track);
    size_t size = strlen(name)+1;
    if (handle && hudMaterialCount < HUD_MATERIALS && size <= sizeof(hudMaterials[0].name)) {
        HudMaterial *m = hudMaterials+hudMaterialCount++;
        memcpy(m->name,name,size);
        m->track = track;
        m->handle = handle;
    }
    return handle;
}
