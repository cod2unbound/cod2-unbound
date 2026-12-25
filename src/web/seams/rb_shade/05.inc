/* Included by src/PC/gfx_d3d/rb_shade.c in the browser build (COD2_HOSTED). */
        extern void webgl2_set_material_shaders(const char *vertex, const char *shader, const float (*constants)[4]);
        extern void webgl2_set_gaussian_pass(int count, const float *taps);
        extern void webgl2_set_material_pass(int multiply, int detail, int eyeOffset, int opaqueLighting);
        int multiplyPass = 0, eyeOffset = 0, opaqueLighting = 0;
        if (!isDx7) {
            const MaterialPassDx9 *dx9Pass = (const MaterialPassDx9 *)pass;
            const MaterialShader *vertex = dx9Pass->vertexShader;
            const char *vertName = vertex ? vertex->name : NULL;
            if (vertName && !strncmp(vertName, "vertcol_eyeofs", 14)) {
                const char *suffix = vertName + 14;
                if (!strncmp(suffix, "_lfog", 5) || !strncmp(suffix, "_efog", 5))
                    suffix += 5;
                eyeOffset = !*suffix || !strcmp(suffix, ".hlsl");
            }
            const MaterialShader *shader = dx9Pass->pixelShader;
            const char *name = shader ? shader->name : NULL;
            /* Heat haze bends a copy of the scene. As a plain picture it would lie on the scene like a smear. */
            if (name && !strncmp(name, "distortion", 10))
                continue;
            if (name && (!strncmp(name, "lmap", 4) || !strncmp(name, "lprobe", 6))) {
                /* The _a variants preserve diffuse alpha. Opaque lighting writes full coverage. */
                const char *suffix = name + (name[1] == 'm' ? 4 : 6);
                opaqueLighting = *suffix == '.' || *suffix == '_' || !*suffix;
                while (*suffix == '_') {
                    const char *token = ++suffix;
                    suffix += strcspn(token, "_.");
                    if (suffix - token == 1 && *token == 'a')
                        opaqueLighting = 0;
                }
            }
            webgl2_set_material_shaders(vertName, name, backEnd->codeConsts);
            extern unsigned Web_GetImageTexture(GfxImage *image);
            extern void webgl2_set_shadow_pass(unsigned texture, const float *matrix);
            if (techType >= TECHNIQUE_POINTLIGHT && techType <= TECHNIQUE_POINTLIGHT_FOG_EXP) {
                extern void webgl2_set_point_pass(unsigned attenuation, int blend);
                const GfxLightDef *def = backEnd->light[0].def;
                webgl2_set_point_pass(def ? Web_GetImageTexture(def->attenuation.image) : 0,
                                      name && strstr(name, "_blend") != NULL);
            } else if (name && !strncmp(name, "shadowcookie_", 13)) {
                const char *role = name + 13;
                int caster = !strncmp(role, "caster", 6);
                int receiver = !strncmp(role, "receiver", 8);
                if (caster) {
                    /* The engine OGL world-view-projection includes the cookie
                     * render target's flipped Y pixel-center correction. */
                    extern void webgl2_set_caster_mvp(const float *matrix);
                    webgl2_set_caster_mvp(RB_GetCodeMatrix_impl(0xD4, 0));
                }
                GfxImage *image = !strncmp(role, "blur", 4) ? backEnd->currentFeedbackImage :
                    dx.renderTargets[R_RENDERTARGET_SHADOWCOOKIE].image;
                webgl2_set_shadow_pass(caster ? 0 : Web_GetImageTexture(image),
                    caster || receiver ? RB_GetCodeMatrix_impl(0xE4, 0) : NULL);
            } else if (name && (!strncmp(name, "lmap", 4) ||
                                (!strncmp(name, "lprobe", 6) && strncmp(name, "lprobe_sm", 9)))) {
                /* The browser's fallback arguments omit implicit samplers.
                 * Lightmaps and moving probes read the projected mask. The
                 * lprobe_sm and lprobe_smc static model programs do not. */
                void *image;
                byte state;
                RB_GetTextureFromCode_impl(TEXTURE_SRC_CODE_DYNAMIC_SHADOWS, &image, &state);
                if (image == dx.renderTargets[R_RENDERTARGET_DYNAMICSHADOWS].image)
                    webgl2_set_shadow_pass(Web_GetImageTexture(image), NULL);
            } else if (name && !strncmp(name, "zfeather", 8)) {
                extern void webgl2_set_feather_pass(unsigned depth, unsigned diffuse, float scale,
                    unsigned outdoor, const float *matrix, float outdoorScale, int fogged);
                const Material *particle = ((materialCommands_t *)RB_TessBase())->material;
                unsigned diffuse = 0, outdoor = 0;
                float scale = 0.0f;
                const float *matrix = NULL;
                for (int i = 0; i < particle->constantCount; ++i)
                    if (!strcmp(particle->constants[i].name, "featherParms"))
                        scale = particle->constants[i].literal[0];
                for (int i = 0; i < particle->textureCount; ++i) {
                    const MaterialTextureDef *texture = &particle->textures[i];
                    if (!strcmp(texture->name, "colorMap")) {
                        byte state;
                        diffuse = Web_GetImageTexture(RB_PrepareMaterialTexture(texture, &state));
                        break;
                    }
                }
                if (!strncmp(name + 8, "_outdoor", 8) && rgp.world) {
                    outdoor = Web_GetImageTexture(rgp.world->outdoorImage);
                    matrix = RB_GetCodeMatrix_impl(0xEC, 0);
                }
                /* A plain zfeather pixel shader also consumes the fog factor from a fogged vertex shader. */
                int fogged = strstr(name, "fog") != NULL || (vertName && strstr(vertName, "fog"));
                webgl2_set_feather_pass(Web_GetImageTexture(dx.renderTargets[R_RENDERTARGET_FLOAT_Z].image),
                    diffuse, scale, outdoor, matrix, backEnd->codeConsts[50][0], fogged);
            }
            if (name && !strncmp(name, "particle_cloud", 14)) {
                extern void webgl2_set_cloud_pass(unsigned outdoor, const float *matrix);
                int outdoor = !strncmp(name + 14, "_outdoor", 8) && rgp.world;
                webgl2_set_cloud_pass(outdoor ? Web_GetImageTexture(rgp.world->outdoorImage) : 0,
                                      outdoor ? RB_GetCodeMatrix_impl(0xEC, 0) : NULL);
            } else if (name && !strncmp(name, "water_l_sun", 11)) {
                extern void webgl2_set_water_pass(unsigned waves, unsigned reflection, const float *color);
                enum { cube = 5 };
                const Material *sea = ((materialCommands_t *)RB_TessBase())->material;
                unsigned waves = 0, reflection = 0;
                const float *color = NULL;
                for (int i = 0; i < sea->textureCount; ++i) {
                    const MaterialTextureDef *texture = &sea->textures[i];
                    byte state;
                    if (!strcmp(texture->name, "normalMap")) {
                        waves = Web_GetImageTexture(RB_PrepareMaterialTexture(texture, &state));
                    } else if (!strcmp(texture->name, "cubicEnvMap")) {
                        GfxImage *around = RB_PrepareMaterialTexture(texture, &state);
                        if (around && around->mapType == cube)
                            reflection = Web_GetImageTexture(around);
                    }
                }
                for (int i = 0; i < sea->constantCount; ++i)
                    if (!strcmp(sea->constants[i].name, "waterColor"))
                        color = sea->constants[i].literal;
                webgl2_set_water_pass(waves, reflection, color);
            }
            static const char filterPrefix[] = "filter_symmetric_";
            if (name && !strncmp(name, filterPrefix, sizeof(filterPrefix) - 1)) {
                const char *suffix = name + sizeof(filterPrefix) - 1;
                if (*suffix >= '1' && *suffix <= '8' && (!suffix[1] || !strcmp(suffix + 1, ".hlsl")))
                    webgl2_set_gaussian_pass(*suffix - '0', backEnd->codeConsts[35]);
            }
            if (name && (!strcmp(name, "mul.hlsl") || !strcmp(name, "mul")))
                multiplyPass = 1;
            else if (name && (!strcmp(name, "mul_pfog.hlsl") || !strcmp(name, "mul_pfog")))
                multiplyPass = 2;
        } else {
            enum { codePicture = 3 };
            const MaterialShaderArgument *pictures = ((const MaterialPassDx7 *)pass)->samplers;
            int sun = pictures[1].type == codePicture && pictures[1].u.codeSampler == TEXTURE_SRC_CODE_SUN_HALF_ANGLE;
            if (sun || (pictures[0].type == codePicture && pictures[0].u.codeSampler == TEXTURE_SRC_CODE_WATER_COLOR)) {
                extern unsigned Web_GetImageTexture(GfxImage *image);
                extern void webgl2_set_dx7_water_pass(unsigned waves, unsigned around);
                const Material *sea = ((materialCommands_t *)RB_TessBase())->material;
                unsigned waves = 0;
                for (int i = 0; sun && i < sea->textureCount; ++i) {
                    byte state;
                    if (!strcmp(sea->textures[i].name, "normalMap"))
                        waves = Web_GetImageTexture(RB_PrepareMaterialTexture(&sea->textures[i], &state));
                }
                webgl2_set_dx7_water_pass(waves, Web_GetImageTexture(sun ? rgp.sunHalfAngleImage : rgp.waterColorImage));
            }
        }
        webgl2_set_material_pass(multiplyPass, detailSampler, eyeOffset, opaqueLighting);
#if COD2_DRAW_TIMING
        extern void Web_BeginDrawTiming(void);
        Web_BeginDrawTiming();
#endif
