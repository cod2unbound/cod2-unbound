/* Included by src/Mac/DirectX_9/CDirect3DDevice.c in the browser build (COD2_HOSTED). */
            webBluesFirst = stride == 0x18 && colorOffset >= 0 && (void *)dev->streams[0] == (void *)dx.smodelCacheVb;
            if (webBluesFirst) colorByteOrder = COLOR_BYTES_RGBA;
            extern void *imp_tess;
            const materialCommands_t *batch = (const materialCommands_t *)imp_tess;
            const GfxEntityLighting *probe = backEndState->currentEntityLighting;
            extern const dvar_t *r_rendererInUse;
            extern struct DxState dxState;
            int dx7 = r_rendererInUse && r_rendererInUse->current.integer == 2;
            webLitNormals = dx7 && dxState.gridLighting && !is2D && normalOffset >= 0 ?
                            vertBase + normalOffset : NULL;
            webWorldMatrix = (const float *)RB_GetActiveWorldMatrix();
            if (webLitNormals) Web_SetDx7NormalMatrix(webWorldMatrix);
            const float *colors = NULL;
            float visibility = 0;
            /* Blended model layers can use the same light probe as opaque surfaces. */
            int usesModelProbe = batch->techType >= TECHNIQUE_LIGHTPROBE_NOT_CACHED_FIRST &&
                                 batch->techType <= TECHNIQUE_LIGHTPROBE_NOT_CACHED_LAST;
            if (!dx7 && !is2D && !usesLightmap && normalOffset >= 0 &&
                (stride == 0x40 || stride == 0x24) && (!dev->alphaBlendEnable || usesModelProbe) &&
                (void *)dev->streams[0] != (void *)dx.smodelCacheVb) {
                if (probe && probe->viewCount == backEndState->viewCount) {
                    colors = probe->colorForDir[0];
                    visibility = probe->sunVisibility;
                } else if (backEndState->currentEntity && backEndState->currentEntity->reType == 2 &&
                           s_world.smodelLightingColorTable && s_world.smodelLightingLookupScale[0] > 0 &&
                           s_world.smodelLightingLookupScale[1] > 0) {
                    /* A rigid static model addresses its two-texel probe by its atlas center. */
                    const float *uv = backEndState->currentEntity->lighting.baseCoords;
                    int width = (int)(0.25f / s_world.smodelLightingLookupScale[0] + 0.5f);
                    int height = (int)(0.25f / s_world.smodelLightingLookupScale[1] + 0.5f);
                    int model = (int)(uv[1] * height) * width + (int)(uv[0] * width);
                    if (model >= 0 && model < s_world.smodelCount) {
                        colors = s_world.smodelLightingColorTable[model][0];
                        visibility = s_world.smodelLightingSunVisTable[model];
                    }
                }
            }
            int pointLight = !dx7 && batch->techType >= TECHNIQUE_POINTLIGHT &&
                             batch->techType <= TECHNIQUE_POINTLIGHT_FOG_EXP;
            int debugNormals = !dx7 && batch->techType == TECHNIQUE_DEBUG_BUMPMAP;
            const GfxVertex *modelVertices = (colors || debugNormals || pointLight) && stride == sizeof(GfxVertex) &&
                normalOffset == offsetof(GfxVertex, normal) ? (const GfxVertex *)vertBase : NULL;
            const GfxSModelCachedVertex *cached = !dx7 && !is2D && !usesLightmap &&
                (void *)dev->streams[0] == (void *)dx.smodelCacheVb &&
                stride == sizeof(GfxSModelCachedVertex) && normalOffset == offsetof(GfxSModelCachedVertex, normal) ?
                (const GfxSModelCachedVertex *)vertBase : NULL;
            int ambientProbe = 0;
            struct WebModelLightingTextures lighting = {0};
            if ((colors || cached) && batch->material && batch->material->techniqueSet) {
                const MaterialTechnique *tech = batch->material->techniqueSet->techniques[batch->techType];
                const MaterialShader *shader = tech && tech->passCount ? tech->passArray.dx9[0].vertexShader : NULL;
                static const char family[] = "lprobe_sm_amb";
                ambientProbe = shader && shader->name && !strncmp(shader->name, family, sizeof(family) - 1);
                /* Dynamic lprobe pixel programs look up two color weights in world-normal space.
                 * The sm and smc families address the static-model lighting volume. */
                const MaterialShader *pixel = tech && tech->passCount == 1 ? tech->passArray.dx9[0].pixelShader : NULL;
                if (cached && pixel && pixel->name && !strncmp(pixel->name, "lprobe_smc", 10) &&
                    (pixel->name[10] == '_' || pixel->name[10] == '.')) {
                    lighting.volume = CDirect3DDevice_GetImageGLId(s_world.smodelLightingImage);
                    lighting.vertex_base = cached->baseLightingCoords;
                    memcpy(lighting.scale, s_world.smodelLightingLookupScale, sizeof(lighting.scale));
                    ambientProbe = shader && shader->name && !strncmp(shader->name, "lprobe_smc_amb", 14);
                } else if (probe && probe->viewCount == backEndState->viewCount && pixel && pixel->name &&
                    !strncmp(pixel->name, "lprobe_", 7) && strncmp(pixel->name, "lprobe_sm", 9)) {
                    extern r_global_permanent_t rgp;
                    for (int i = 0; i < 2; ++i)
                        lighting.weight_cubes[i] = CDirect3DDevice_GetImageGLId(rgp.lightGridWeightsImage[i]);
                } else if (pixel && pixel->name && !strncmp(pixel->name, "lprobe_sm", 9) &&
                           (pixel->name[9] == '_' || pixel->name[9] == '.') &&
                           backEndState->currentEntity && backEndState->currentEntity->reType == 2) {
                    lighting.volume = CDirect3DDevice_GetImageGLId(s_world.smodelLightingImage);
                    memcpy(lighting.base, backEndState->currentEntity->lighting.baseCoords, sizeof(lighting.base));
                    memcpy(lighting.scale, s_world.smodelLightingLookupScale, sizeof(lighting.scale));
                }
            }
            const float *tangent = modelVertices ? modelVertices->tangent : NULL;
            const float *binormal = modelVertices ? modelVertices->binormal : NULL;
            if (cached) {
                tangent = cached->tangent;
                binormal = cached->binormal;
            }
            webgl2_set_model_probe(colors, visibility, ambientProbe, webWorldMatrix,
                                   colors || lighting.volume ? vertBase + normalOffset : NULL, stride,
                                   tangent, binormal, &lighting);
            if (!dx7 && usesLightmap && stride == sizeof(GfxWorldVertex) && webWorldMatrix &&
                normalOffset == offsetof(GfxWorldVertex, normal)) {
                const GfxWorldVertex *vertex = (const GfxWorldVertex *)vertBase;
                webgl2_set_world_frame(vertex->normal, vertex->tangent, vertex->binormal, stride, webWorldMatrix);
            }
            if ((debugNormals || pointLight) && tangent && binormal && webWorldMatrix)
                webgl2_set_world_frame((const float *)(vertBase + normalOffset), tangent, binormal, stride, webWorldMatrix);
            enum { D3DBLEND_ONE = 2, D3DBLEND_SRCALPHA = 5, D3DBLEND_INVSRCALPHA = 6 };
            int additive = dev->alphaBlendEnable && dev->destBlend == D3DBLEND_ONE &&
                           (dev->srcBlend == D3DBLEND_ONE || dev->srcBlend == D3DBLEND_SRCALPHA);
            int fogged, usePassFog;
            if (dx7) {
                /* RB_SetupPassDx7 applies the material fog bit and its fog-to-black choice. */
                fogged = !is2D && dev->fogEnable;
                usePassFog = 1;
            } else {
                /* RB_DrawSpriteCmd selects plain unlit even in a foggy scene.
                 * World surfaces select separate linear and exponential fog variants. */
                fogged = !is2D && batch->techType != TECHNIQUE_UNLIT &&
                    (pointLight || !dev->alphaBlendEnable || additive ||
                     (dev->srcBlend == D3DBLEND_SRCALPHA && dev->destBlend == D3DBLEND_INVSRCALPHA));
                int lightmapPass = batch->techType >= TECHNIQUE_LIGHTMAP &&
                                   batch->techType <= TECHNIQUE_LIGHTMAP_FOG_EXP;
                /* The DX9 multiply shader reads scene fog in its color calculation. */
                usePassFog = lightmapPass || (additive && !webgl2_uses_multiply_fog());
            }
            Web_SetWorldMaterial(pointLight || debugNormals || (usesLightmap && !dx7World) || colors || lighting.volume ? batch->material : NULL,
                                 usesLightmap && !dx7World ? batch->lmapIndex : -1, dx7, fogged,
                                 usePassFog ? &dev->fogColor : NULL);
