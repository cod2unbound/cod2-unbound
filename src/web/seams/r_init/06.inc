/* Included by src/PC/gfx_d3d/r_init.c in the browser build (COD2_HOSTED). */
            extern const dvar_t *r_aaSamples;
            extern void webgl2_set_samples(int, int, int, int);
            extern int webgl2_scene_has_alpha(void), webgl2_scene_antialiased(void);
#if COD2_HOSTED
            extern void Web_ChooseScene(int, int), Web_SceneMade(void);
            Web_ChooseScene(width, height);
#endif
            webgl2_set_samples(r_aaSamples->current.integer, width, height, renderer != 2);
#if COD2_HOSTED
            Web_SceneMade();
#endif
            dx.hasSeparateAlphaBlend = renderer != 2 && webgl2_scene_has_alpha();
            /* WebGL 2 supports both polygonOffset terms. Without the slope
             * capability the renderer doubles the constant bias for decals. */
            dx.slopeScaleDepthBias = 1;
            /* WebGL 2 supports complete cubemap mip chains. Without this flag
             * the image loader allocates and uploads only the largest faces. */
            dx.canMipCubemaps = 1;
            /* WebGL 2 subtracts and takes the smaller or larger value too. Without this flag such a
             * material of a map or mod is replaced by black. */
            dx.hasBlendOp = 1;
            /* r_aaAlpha has edges to smooth when the scene has samples. */
            dx.hasTransparencyMsaa = webgl2_scene_antialiased();
            dx.maxAnisotropy = EM_ASM_INT({
                const gl = GLctx;
                const ext = gl.getExtension('EXT_texture_filter_anisotropic');
                return ext ? gl.getParameter(ext.MAX_TEXTURE_MAX_ANISOTROPY_EXT) : 1;
            });
            /* The map loader joins lightmaps up to this size, and pictures above it are refused. A lost
             * context answers nothing; WebGL 2 promises at least 2048. */
            vidConfig.maxTextureSize = EM_ASM_INT({
                return Math.max(2048, GLctx.getParameter(GLctx.MAX_TEXTURE_SIZE) || 0);
            });
            /* WebGL 2 provides at least the 16 fragment samplers exposed by D3D9. */
            vidConfig.maxTextureMaps = 16;
