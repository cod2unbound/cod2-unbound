/* Shaders and pipelines made while a map loads (COD2_MAC_D3D9 builds).
 *
 * The graphics driver makes the program for a combination of shaders, blending
 * and target the first time something is drawn with it, and that takes 20 to 100
 * milliseconds: the first shot, the first look through a scope or the first
 * grenade on a map stood still for that long. Everything that can be drawn is
 * known when a map has loaded, because its materials are loaded: the map's own,
 * the models', the effects' and the HUD's.
 *
 * So at the end of loading, where the game touches every image once for the same
 * reason (rb_imagetouch.c), each material is taken through the game's own draw
 * code once for each way the scene draws it, with drawing turned off in the
 * graphics layer (d3d9metal_prepare_draws). The layer sees the state the real
 * draw will have and makes what it needs, on several threads. Nothing is drawn,
 * so no picture changes. Loading waits for that at most PREPARE_WAIT_MS; the rest is
 * finished in the background, and a draw that needs one of the rest gets it first.
 *
 * What a player meets first is asked for first: effects and the view weapon,
 * then the HUD's pictures (scopes, the hurt view), models, the map, and last the
 * passes that share most of their programs. */
#if COD2_MAC_D3D9
#include "common_types.h"
#include "imports.h"
#include <stdint.h>
#include <string.h>

extern void RB_BeginSurface(const Material *material, MaterialTechniqueType techType, int lmapIndex);
extern void RB_EndSurface(void);
extern void RB_DrawTechnique(MaterialVertexDeclType vertDeclType, const GfxDrawPrimArgs *args);
extern int RB_SetIndexData(const r_index_t *indices, int indexCount);
extern void RB_ChangeStreamSource(int streamIndex, IDirect3DVertexBuffer9 *vb, int vertexOffset, int vertexStride);
extern void RB_SetRenderTarget(GfxRenderTargetId newTargetId);
extern void RB_PrepareSceneTarget(int scene); /* rb_backend.c */
extern void MacD3D9_PrepareDraws(void *device, int on, unsigned waitMS); /* mac_d3d9.c */
extern int R_UseZFeather(void);
extern int RB_SceneTarget_Samples(void);
/* rb_fxlayer.c */
extern int RB_FxLayer_Holds(unsigned stateBits0, unsigned stateBits1);
extern void RB_FxLayer_SceneFloatZ(void *texture);
extern void RB_FxLayer_DepthOnly(void *device, int on);
extern void RB_FxLayer_PrepareRun(void *device, int samples, void (*effects)(void));
extern void RB_FxLayer_PrepareDepthPass(void *device, void (*scene)(void));

extern r_backEndGlobals_t backEnd;
extern r_global_permanent_t rgp;
extern r_globals_t rg;
extern GfxBackEndData *backEndData;
extern DxGlobals dx;
extern materialCommands_t tess;
extern const dvar_t *r_rendererInUse;
extern const dvar_t *r_fullbright;
extern const dvar_t *sc_enable;
extern void MatrixIdentity44(float (*out)[4]);
extern void RB_ChangeGenTexCoords(int samplerIndex, int genTexCoords);

enum { PREPARE_WAIT_MS = 400, NO_LIGHTMAP = 0x1f, MAX_MATERIALS = 1024, ARG_CODE_SAMPLER = 3 };

enum { SORT_KEY_EFFECTS = 25, STATE1_DEPTH_WRITE = 1, STATE1_DECAL = 0x30, LIGHTS_DX7 = 8 };

static int emissive; /* the technique this frame's effects are drawn with */
static int fogged;   /* what the fog adds to a technique */
static int depthWriters; /* only what writes depth: the pass that draws nothing else */
static unsigned char worldLightmap[MAX_MATERIALS]; /* 1 + the lightmap of a surface with this material */
static unsigned char worldNoLightmap[MAX_MATERIALS]; /* a surface with this material has none */
/* Materials of one technique set and one state need the same programs, whatever their
 * pictures: the first of them stands for all (alike), once in each walk of the list. */
static unsigned short alike[MAX_MATERIALS];
static unsigned walked[MAX_MATERIALS], walk;

static int StateMapFits(const Material *material, const MaterialStateMap *map)
{
    if (!map)
        return 0;
    for (int set = 0; set < 11; ++set) {
        const MaterialStateMapRuleSet *rules = map->ruleSet[set];
        int rule;
        for (rule = 0; rule < rules->ruleCount; ++rule) {
            const MaterialStateMapRule *r = &rules->rules[rule];
            if ((material->stateBits[0] & r->stateBitsMask[0]) == r->stateBitsValue[0] &&
                (material->stateBits[1] & r->stateBitsMask[1]) == r->stateBitsValue[1])
                break;
        }
        if (rule == rules->ruleCount)
            return 0;
    }
    return 1;
}

static int SamplerFits(const MaterialShaderArgument *arg, int lightmap)
{
    const GfxWorld *world = rgp.world;
    if (arg->type != ARG_CODE_SAMPLER)
        return 1;
    switch (arg->u.codeSampler) {
    case TEXTURE_SRC_CODE_LIGHTMAP_0:
    case TEXTURE_SRC_CODE_LIGHTMAP_1:
    case TEXTURE_SRC_CODE_LIGHTMAP_2:
    case TEXTURE_SRC_CODE_LIGHTMAP_3:
        return world && lightmap != NO_LIGHTMAP && lightmap < world->lightmapCount;
    case TEXTURE_SRC_CODE_SMODEL_LIGHTING:
        return world && world->smodelLightingImage;
    case TEXTURE_SRC_CODE_SKY:
        return world && world->skyImage;
    case TEXTURE_SRC_CODE_OUTDOOR:
        return world && world->outdoorImage;
    default:
        return 1;
    }
}

/* Whether the game could draw the material this way. The draw code ends the game over
 * a material that does not fit its technique, and here every pair is tried. */
static int Drawable(const Material *material, const MaterialTechnique *technique, MaterialVertexDeclType decl, int lightmap)
{
    int dx7 = r_rendererInUse->current.integer == 2;
    for (int pass = 0; pass < technique->passCount; ++pass) {
        if (dx7) {
            const MaterialPassDx7 *p = &technique->passArray.dx7[pass];
            if (!StateMapFits(material, p->stateMap) || !SamplerFits(&p->samplers[0], lightmap) ||
                !SamplerFits(&p->samplers[1], lightmap))
                return 0;
        } else {
            const MaterialPassDx9 *p = &technique->passArray.dx9[pass];
            if (!StateMapFits(material, p->stateMap) || !p->vertexShader || !p->pixelShader || !p->vertexDecl ||
                !p->vertexDecl->decl[decl])
                return 0;
            for (int arg = 0; arg < p->pixelArgCount; ++arg)
                if (!SamplerFits(&p->pixelArgs[arg], lightmap))
                    return 0;
        }
    }
    return technique->passCount != 0;
}

/* Returns 1 when the material can be drawn this way. */
static int Prepare(const Material *material, int techType, MaterialVertexDeclType decl, int lightmap)
{
    static const r_index_t indices[3] = { 0, 0, 0 };
    int dx7 = r_rendererInUse->current.integer == 2;
    IDirect3DVertexBuffer9 *vb;
    GfxDrawPrimArgs args;
    int stride;

    if (!material || !material->techniqueSet || (depthWriters && !(material->stateBits[1] & STATE1_DEPTH_WRITE)))
        return 0;
    const MaterialTechnique *technique = material->techniqueSet->techniques[techType];
    if (!technique || !Drawable(material, technique, decl, lightmap))
        return 0;
    /* The buffers and strides RB_EndSurface and rb_tess.c draw each layout from. */
    if (decl == VERTDECL_WORLD) {
        vb = rgp.world ? rgp.world->vd.worldVb : NULL;
        stride = dx7 ? 0x20 : 0x44;
    } else if (decl == VERTDECL_STATICMODELCACHE) {
        vb = dx.smodelCacheVb;
        stride = dx7 ? 0x18 : 0x40;
    } else if (decl == VERTDECL_POS_TEX) {
        vb = dx.particleCloudVertexBuffer;
        stride = 0x14;
    } else {
        vb = dx.dynamicVertexBuffer ? (IDirect3DVertexBuffer9 *)dx.dynamicVertexBuffer->buffer : NULL;
        stride = dx7 ? 0x24 : 0x40;
    }
    if (!vb)
        return 0;
    RB_BeginSurface(material, (MaterialTechniqueType)techType, lightmap);
    memset(&args, 0, sizeof args);
    args.vertexCount = 3;
    args.primCount = 1;
    args.u.buf.baseIndex = RB_SetIndexData(indices, 3);
    RB_ChangeStreamSource(0, vb, 0, stride);
    RB_DrawTechnique(decl, &args);
    return 1;
}

static void FindAlike(void)
{
    for (int i = 0; i < rgp.materialCount && i < MAX_MATERIALS; ++i) {
        const Material *a = rgp.sortedMaterials[i];
        int j;
        for (j = 0; j < i; ++j) {
            const Material *b = rgp.sortedMaterials[j];
            if (alike[j] == j && a->techniqueSet == b->techniqueSet && a->stateBits[0] == b->stateBits[0] &&
                a->stateBits[1] == b->stateBits[1])
                break;
        }
        alike[i] = (unsigned short)j;
    }
}

/* Material `i` of the list, unless one like it was drawn in this walk. */
static void PrepareOnce(int i, int techType, MaterialVertexDeclType decl, int lightmap)
{
    if (walked[alike[i]] != walk && Prepare(rgp.sortedMaterials[i], techType, decl, lightmap))
        walked[alike[i]] = walk;
}

static void PrepareAll(int techType, MaterialVertexDeclType decl)
{
    ++walk;
    for (int i = 0; i < rgp.materialCount && i < MAX_MATERIALS; ++i)
        PrepareOnce(i, techType, decl, NO_LIGHTMAP);
}

static void PrepareWorld(int techType)
{
    ++walk;
    for (int i = 0; i < rgp.materialCount && i < MAX_MATERIALS; ++i)
        if (worldLightmap[i] || worldNoLightmap[i])
            PrepareOnce(i, techType, VERTDECL_WORLD, worldLightmap[i] ? worldLightmap[i] - 1 : NO_LIGHTMAP);
}

/* Models, and the map's surfaces without a lightmap, which are lit as models are
 * (rb_backend.c: RB_RenderDrawSurfList). */
static void PrepareLit(void)
{
    PrepareAll(TECHNIQUE_LIGHTPROBE + fogged, VERTDECL_GENERIC);
    ++walk;
    for (int i = 0; i < rgp.materialCount && i < MAX_MATERIALS; ++i)
        if (worldNoLightmap[i])
            PrepareOnce(i, TECHNIQUE_LIGHTPROBE + fogged, VERTDECL_WORLD, NO_LIGHTMAP);
    PrepareAll(TECHNIQUE_LIGHTPROBE_SMODEL + fogged, VERTDECL_GENERIC);
}

/* Marks (bullet holes, burns) lie on the map's surfaces and are drawn as those are. */
static void PrepareMarks(int techType)
{
    ++walk;
    for (int i = 0; i < rgp.materialCount && i < MAX_MATERIALS; ++i)
        if (!worldLightmap[i] && (rgp.sortedMaterials[i]->stateBits[1] & STATE1_DECAL))
            PrepareOnce(i, techType, VERTDECL_WORLD, rgp.world->lightmapCount ? 0 : NO_LIGHTMAP);
}

/* The effects the layer can hold (rb_backend.c: RB_SurfInFxLayer). */
static void PrepareLayerEffects(void)
{
    static const MaterialVertexDeclType layouts[] = { VERTDECL_GENERIC, VERTDECL_POS_TEX };
    int dx7 = r_rendererInUse->current.integer == 2;
    for (int layout = 0; layout < (dx7 ? 1 : 2); ++layout) {
        ++walk;
        for (int i = 0; i < rgp.materialCount && i < MAX_MATERIALS; ++i) {
            const Material *material = rgp.sortedMaterials[i];
            if (material->info.sortKey >= SORT_KEY_EFFECTS &&
                RB_FxLayer_Holds((unsigned)material->stateBits[0], (unsigned)material->stateBits[1]))
                PrepareOnce(i, emissive, layouts[layout], NO_LIGHTMAP);
        }
    }
}

/* The DirectX 7 look lights a model with as many of the device's lights as the place it
 * stands in needs, all of them directional (rb_light.c: RB_DeriveEntityLights), and each
 * number has a program of its own. The game sets every light anew for each lit model. */
static void SetLightsDx7(int count)
{
    typedef HRESULT (*LightEnableFn)(void *, DWORD, BOOL);
    typedef HRESULT (*SetLightFn)(void *, DWORD, const D3DLIGHT9 *);
    void *device = dx.device, **vtable = *(void ***)device;
    D3DLIGHT9 light;

    memset(&light, 0, sizeof light);
    light.Type = D3DLIGHT_DIRECTIONAL;
    light.Direction.z = 1.0f;
    for (int i = 0; i < LIGHTS_DX7; ++i) {
        if (i < count)
            ((SetLightFn)vtable[0xcc / 4])(device, (DWORD)i, &light);
        ((LightEnableFn)vtable[0xd4 / 4])(device, (DWORD)i, i < count);
    }
}

static void PrepareLitDx7(void)
{
    for (int count = 1; count <= LIGHTS_DX7; ++count) {
        SetLightsDx7(count);
        PrepareLit();
    }
    SetLightsDx7(0);
}

/* The scene's depth alone, for the effects layer (r_scene.c: R_RenderScene). */
static void PrepareDepthPass(void)
{
    depthWriters = 1;
    if (r_rendererInUse->current.integer == 2) {
        PrepareWorld(TECHNIQUE_SKY);
        PrepareWorld(TECHNIQUE_LIGHTMAP + fogged);
        PrepareAll(TECHNIQUE_LIGHTPROBE_SMODEL_CACHED + fogged, VERTDECL_STATICMODELCACHE);
        PrepareLitDx7();
    } else {
        PrepareWorld(TECHNIQUE_DEPTH_PREPASS);
        PrepareAll(TECHNIQUE_DEPTH_PREPASS, VERTDECL_GENERIC);
        PrepareAll(TECHNIQUE_DEPTH_PREPASS, VERTDECL_STATICMODELCACHE);
    }
    depthWriters = 0;
}

/* Soldiers' shadows (r_shadowcookie.c): the soldier into a small picture, blurred there,
 * and then the ground, the walls and the props it falls on. */
static void PrepareShadows(void)
{
    if (!sc_enable->current.enabled || !dx.renderTargets[R_RENDERTARGET_SHADOWCOOKIE].colorSurface ||
        !dx.renderTargets[R_RENDERTARGET_DYNAMICSHADOWS].colorSurface)
        return;
    RB_SetRenderTarget(R_RENDERTARGET_SHADOWCOOKIE);
    PrepareAll(TECHNIQUE_SHADOWCOOKIE_CASTER, VERTDECL_GENERIC);
    Prepare(rgp.shadowCookieBlurMaterial, TECHNIQUE_UNLIT, VERTDECL_GENERIC, NO_LIGHTMAP);
    RB_SetRenderTarget(R_RENDERTARGET_DYNAMICSHADOWS);
    PrepareWorld(TECHNIQUE_SHADOWCOOKIE_RECEIVER);
    PrepareAll(TECHNIQUE_SHADOWCOOKIE_RECEIVER, VERTDECL_GENERIC);
    PrepareAll(TECHNIQUE_SHADOWCOOKIE_RECEIVER, VERTDECL_STATICMODELCACHE);
    RB_SetRenderTarget(R_RENDERTARGET_FRAME_BUFFER);
}

void RB_PreparePipelines(void)
{
    const GfxWorld *world = rgp.world;
    int dx7 = r_rendererInUse->current.integer == 2;
    int feather = !dx7 && R_UseZFeather();
    GfxFog fog = backEndData->fogSettings;
    GfxRenderTargetId postSun = backEnd.resolvedPostSunTarget, scene = backEnd.resolvedSceneTarget;
    GfxEntity *entity = backEnd.currentEntity;
    GfxEntityLighting *lighting = backEnd.currentEntityLighting;
    Bool flat = backEnd.projection2D;
    GfxLightDef *lights[2] = { backEnd.light[0].def, backEnd.light[1].def };
    GfxImage *feedback = backEnd.currentFeedbackImage;
    const GfxViewParms *view = backEnd.viewParms;
    static GfxViewParms standIn;

    if (!world || !rgp.dlightDef || r_fullbright->current.enabled)
        return;
    if (tess.indexCount || tess.optimizedIndexCount)
        RB_EndSurface();

    FindAlike();
    memset(worldLightmap, 0, sizeof worldLightmap);
    memset(worldNoLightmap, 0, sizeof worldNoLightmap);
    for (int i = 0; i < world->surfaceCount; ++i) {
        const Material *material = world->surfaces[i].material;
        int lightmap = world->surfaces[i].lightmapIndex & NO_LIGHTMAP;
        if (!material || material->info.sortedIndex >= MAX_MATERIALS)
            continue;
        if (lightmap == NO_LIGHTMAP)
            worldNoLightmap[material->info.sortedIndex] = 1;
        else if (!worldLightmap[material->info.sortedIndex])
            worldLightmap[material->info.sortedIndex] = (unsigned char)(1 + lightmap);
    }

    /* The frame the first scene will be drawn in: its fog, and pictures of the scene to read. */
    if (rg.fogIndex && rg.fogSettings[rg.fogIndex].registered)
        backEndData->fogSettings = rg.fogSettings[rg.fogIndex];
    fogged = backEndData->fogSettings.techniqueOffset;
    backEnd.resolvedPostSunTarget = R_RENDERTARGET_RESOLVED_POST_SUN;
    backEnd.resolvedSceneTarget = R_RENDERTARGET_RESOLVED_SCENE;
    backEnd.currentFeedbackImage = rgp.whiteImage;
    backEnd.currentEntity = &backEnd.worldEntity;
    backEnd.currentEntityLighting = NULL;
    backEnd.light[0].def = backEnd.light[1].def = rgp.dlightDef; /* no light is set before the first scene */

    /* Nor is there a camera: the DirectX 7 look takes reflections from it. */
    MatrixIdentity44(standIn.viewMatrix.m);
    MatrixIdentity44(standIn.projectionMatrix.m);
    MatrixIdentity44(standIn.viewProjectionMatrix.m);
    MatrixIdentity44(standIn.inverseViewProjectionMatrix.m);
    backEnd.viewParms = &standIn;

    MacD3D9_PrepareDraws(dx.device, 1, 0);

    /* The HUD's pictures go onto the back buffer, in two dimensions. */
    backEnd.projection2D = 1;
    PrepareAll(TECHNIQUE_UNLIT, VERTDECL_GENERIC);

    backEnd.projection2D = 0;
    RB_PrepareSceneTarget(1);
    emissive = (feather ? TECHNIQUE_EMISSIVE_FEATHERED : TECHNIQUE_EMISSIVE) + fogged;
    PrepareAll(emissive, VERTDECL_GENERIC);
    PrepareAll(TECHNIQUE_UNLIT, VERTDECL_GENERIC); /* the sun, coronas and full-screen quads */
    PrepareLit();
    PrepareWorld(TECHNIQUE_LIGHTMAP + fogged);
    PrepareMarks(TECHNIQUE_LIGHTMAP + fogged);
    PrepareWorld(emissive);
    PrepareMarks(emissive);
    if (!dx7)
        PrepareAll(emissive, VERTDECL_POS_TEX);
    PrepareAll(TECHNIQUE_LIGHTPROBE_SMODEL_CACHED + fogged, VERTDECL_STATICMODELCACHE);
    PrepareAll(emissive, VERTDECL_STATICMODELCACHE);
    PrepareWorld(TECHNIQUE_SKY);
    if (dx7)
        PrepareLitDx7();
    PrepareShadows();
    RB_PrepareSceneTarget(1);
    if (!dx7) {
        if (feather) {
            RB_SetRenderTarget(R_RENDERTARGET_FLOAT_Z);
            PrepareWorld(TECHNIQUE_BUILD_FLOAT_Z);
            RB_FxLayer_DepthOnly(dx.device, 1); /* models are drawn into its depth alone */
            PrepareAll(TECHNIQUE_BUILD_FLOAT_Z, VERTDECL_GENERIC);
            PrepareAll(TECHNIQUE_BUILD_FLOAT_Z, VERTDECL_STATICMODELCACHE);
            RB_FxLayer_DepthOnly(dx.device, 0);
        }
        RB_SetRenderTarget(R_RENDERTARGET_FRAME_BUFFER);
        PrepareWorld(TECHNIQUE_POINTLIGHT + fogged);
        PrepareMarks(TECHNIQUE_POINTLIGHT + fogged);
        PrepareAll(TECHNIQUE_POINTLIGHT + fogged, VERTDECL_GENERIC);
        PrepareAll(TECHNIQUE_POINTLIGHT + fogged, VERTDECL_STATICMODELCACHE);
    }
    {
        GfxImage *image = feather ? (GfxImage *)dx.renderTargets[R_RENDERTARGET_FLOAT_Z].image : NULL;
        if (!feather)
            RB_FxLayer_PrepareDepthPass(dx.device, PrepareDepthPass);
        RB_FxLayer_SceneFloatZ(image ? (void *)image->texture.map : NULL);
        RB_FxLayer_PrepareRun(dx.device, RB_SceneTarget_Samples(), PrepareLayerEffects);
    }

    RB_PrepareSceneTarget(0);
    MacD3D9_PrepareDraws(dx.device, 0, PREPARE_WAIT_MS);

    /* A reflection's transform is set when a stage starts to reflect, not in every draw:
     * the first real one has to set its own, from the real camera. */
    if (dx7) {
        RB_ChangeGenTexCoords(0, 0);
        RB_ChangeGenTexCoords(1, 0);
    }
    backEnd.viewParms = view;

    backEndData->fogSettings = fog;
    backEnd.resolvedPostSunTarget = postSun;
    backEnd.resolvedSceneTarget = scene;
    backEnd.currentFeedbackImage = feedback;
    backEnd.currentEntity = entity;
    backEnd.currentEntityLighting = lighting;
    backEnd.projection2D = flat;
    backEnd.light[0].def = lights[0];
    backEnd.light[1].def = lights[1];
    tess.material = NULL;
}
#endif
