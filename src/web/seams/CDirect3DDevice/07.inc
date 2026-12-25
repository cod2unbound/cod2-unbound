/* Included by src/Mac/DirectX_9/CDirect3DDevice.c in the browser build (COD2_HOSTED). */
unsigned Web_GetImageTexture(GfxImage *image)
{
    return CDirect3DDevice_GetImageGLId(image);
}

extern GfxImage *RB_PrepareMaterialTexture(const MaterialTextureDef *texture, byte *samplerState);

static void Web_SetWorldMaterial(const Material *material, int lightmapIndex, int dx7, int fogged, const DWORD *passFogColor)
{
    extern GfxWorld s_world;
    extern r_global_permanent_t rgp;
    extern GfxBackEndData *backEndData;
    extern const dvar_t *r_fog;
    extern const dvar_t *r_zfar;
    extern const dvar_t *r_specularColorScale;
    extern r_backEndGlobals_t backEnd;
    extern DxGlobals dx;
    unsigned maps[8] = {0};
    float fog[4] = {0}, fogColor[3] = {0};
    if (fogged && backEndData && r_fog && r_fog->current.enabled) {
        const GfxFog *settings = &backEndData->fogSettings;
        if (settings->registered) {
            /* Negative modes select DX7 fixed-function eye depth in the vertex shader. */
            fog[0] = (float)settings->techniqueOffset * (dx7 ? -1.0f : 1.0f);
            fog[1] = settings->fogStart;
            /* RB_SetIteratorFog uses the far override for its linear fog end. */
            fog[2] = r_zfar && r_zfar->current.value != 0.0f ? r_zfar->current.value : settings->fogEnd;
            fog[3] = settings->density;
            for (int i = 0; i < 3; ++i) {
                unsigned value = passFogColor ? (*passFogColor >> (16 - 8 * i)) & 255 : settings->color.array[2-i];
                fogColor[i] = value / 255.0f;
            }
        }
    }
    if (lightmapIndex >= 0 && lightmapIndex < s_world.lightmapCount && s_world.lightmaps) {
        for (int i = 1; i < 4; ++i)
            maps[i+2] = CDirect3DDevice_GetImageGLId(s_world.lightmaps[lightmapIndex][i]);
        maps[6] = CDirect3DDevice_GetImageGLId(rgp.lightmapWeightsImage);
    }
    float scale[2] = {0};
    if (material) {
        for (int i = 0; i < material->textureCount; ++i) {
            const MaterialTextureDef *tex = &material->textures[i];
            int stage;
            if (tex->semantic == 3) stage = 0;
            else if (tex->semantic == 4) stage = 1;
            else if (tex->semantic == 2 && tex->name && !strcmp(tex->name, "detailMap")) stage = 2;
            else continue;
            byte samplerState;
            maps[stage] = CDirect3DDevice_GetImageGLId(RB_PrepareMaterialTexture(tex, &samplerState));
            if (maps[stage]) {
                if (!(samplerState & 0x0f))
                    samplerState |= backEnd.defaultSamplerState;
                DWORD filter = samplerState & 3;
                DWORD mipFilter = (samplerState >> 2) & 3;
                int samples = dx.maxAnisotropy > 1 ? 1 : 0;
                if (filter == D3DTEXF_ANISOTROPIC && dx.anisotropy > 1)
                    samples = dx.anisotropy;
                webgl2_bind_material_sampler(stage, samplerState, CDirect3DDevice_MapTextureMinFilter(filter, mipFilter),
                                             CDirect3DDevice_MapTextureMagFilter(filter), samples);
            }
        }
        if (maps[1])
            maps[7] = CDirect3DDevice_GetImageGLId(rgp.specularityImage);
        for (int i = 0; maps[2] && i < material->constantCount; ++i) {
            const MaterialConstantDef *constant = &material->constants[i];
            if (constant->name && !strcmp(constant->name, "detailScale")) {
                scale[0] = constant->literal[0];
                scale[1] = constant->literal[1];
                break;
            }
        }
        if (!(scale[0] > 0 && scale[1] > 0)) maps[2] = 0;
    }
    webgl2_set_world_material(maps, scale, s_world.sunLight.position, s_world.sunLight.color,
                              r_specularColorScale ? r_specularColorScale->current.value : 1.0f, fog, fogColor);
}

/* The surface that stands for the canvas, after the canvas got another size. */
void Web_SizeBackBuffer(int width, int height)
{
    extern DxGlobals dx;
    extern void Web_SetSurfaceSize(void *surface, int width, int height);
    DeviceImpl *dev = (DeviceImpl *)(void *)dx.device;
    Web_SetSurfaceSize(dev->backBuffer, width, height);
    dev->renderTarget = dev->backBuffer;
    dev->viewportW = width;
    dev->viewportH = height;
}
