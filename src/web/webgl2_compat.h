#ifndef WEB_WEBGL2_COMPAT_H
#define WEB_WEBGL2_COMPAT_H

#ifdef __EMSCRIPTEN__

int webgl2_prepare_programs(void);
void webgl2_upload_surface(unsigned int target, int level, int internalFormat, int width, int height,
                           int depth, unsigned int format, unsigned int type, const void *pixels, int allocate);
int webgl2_copy_backbuffer(unsigned texture, int level, int rgba8,
                           int srcWidth, int srcHeight, int width, int height, int linear);
int webgl2_set_cookie_texture(unsigned texture);
void webgl2_set_caster_mvp(const float *matrix);
void webgl2_set_shadow_pass(unsigned texture, const float *matrix);
int webgl2_set_filter_texture(unsigned texture);
int webgl2_set_float_z_texture(unsigned texture, int width, int height);
void webgl2_read_pixels_rgba(int x, int y, int width, int height, void *pixels);
struct WebModelLightingTextures {
    unsigned weight_cubes[2];
    unsigned volume;
    const unsigned short *vertex_base;
    float base[3], scale[3];
};

void webgl2_set_model_probe(const float *colors, float visibility, int ambient, const float *matrix,
                            const void *normals, unsigned stride, const void *tangents, const void *binormals,
                            const struct WebModelLightingTextures *lighting);
void webgl2_set_world_frame(const float *normal, const float *tangent, const float *binormal,
                            unsigned stride, const float *matrix);
void webgl2_bind_material_sampler(int stage, unsigned state, unsigned min_filter, unsigned mag_filter, int anisotropy);
void webgl2_forget_material_texture(unsigned texture);
int webgl2_glow_uses_second_sampler(void);
void webgl2_set_feather_pass(unsigned depth, unsigned diffuse, float scale,
                             unsigned outdoor, const float *matrix, float outdoor_scale, int fogged);
void webgl2_set_point_pass(unsigned attenuation, int blend);
void webgl2_set_material_shaders(const char *vertex, const char *shader, const float (*constants)[4]);
void webgl2_set_gaussian_pass(int count, const float *taps);
enum { WEBGL2_MULTIPLY_CURRENT_ALPHA = 3 };
void webgl2_set_material_pass(int multiply, int detail, int eyeOffset, int opaqueLighting);
void webgl2_set_texture_alpha(int texture_only);
void webgl2_set_constant_color(unsigned argb);
void webgl2_set_cloud_pass(unsigned outdoor, const float *matrix);
void webgl2_set_dx7_water_pass(unsigned waves, unsigned around);
void webgl2_set_water_pass(unsigned waves, unsigned reflection, const float *color);
int webgl2_uses_multiply_fog(void);
int webgl2_scene_antialiased(void);
void webgl2_set_coverage_pass(int wanted);
void webgl2_set_blend_operation(unsigned color, unsigned alpha);
/* fog[0] is the signed technique offset: negative for DX7 eye depth, positive for DX9 radial distance. */
void webgl2_set_world_material(const unsigned maps[8], const float scale[2], const float sun[3],
                              const float color[3], float specular_scale, const float fog[4],
                              const float fog_color[3]);
void glActiveTextureARB(unsigned int texture);
void glAlphaFunc(unsigned int func, float ref);
void glBindProgramARB(unsigned int target, unsigned int program);
void glBindTexture(unsigned int target, unsigned int texture);
void glBindVertexArray(unsigned int array);
void glBlendFunc(unsigned int sfactor, unsigned int dfactor);
void glClear(unsigned int mask);
void glClearColor(float red, float green, float blue, float alpha);
void glClearDepth(double depth);
void glClearStencil(int s);
void glClientActiveTextureARB(unsigned int texture);
void glColor4f(float red, float green, float blue, float alpha);
void glColorMask(unsigned char red, unsigned char green, unsigned char blue, unsigned char alpha);
void glColorPointer(int size, unsigned int type, int stride, const void *pointer);
void glDepthFunc(unsigned int func);
void glDepthMask(unsigned char flag);
void glDepthRange(double zNear, double zFar);
void glDisableClientState(unsigned int array);
void glEnableClientState(unsigned int array);
void glFogfv(unsigned int pname, const float *params);
unsigned int glGetError(void);
void glGetIntegerv(unsigned int pname, int *data);
void glLoadIdentity(void);
void glLoadMatrixf(const float *m);
void glMatrixMode(unsigned int mode);
void glProgramEnvParameter4fvARB(unsigned int target, unsigned int index, const float *params);
void glScalef(float x, float y, float z);
void glTexCoordPointer(int size, unsigned int type, int stride, const void *pointer);
void glTexEnvfv(unsigned int target, unsigned int pname, const float *params);
void glTexEnvi(unsigned int target, unsigned int pname, int param);
void glTexParameteri(unsigned int target, unsigned int pname, int param);
void glVertexPointer(int size, unsigned int type, int stride, const void *pointer);
void glViewport(int x, int y, int width, int height);

void webgl2_glGetIntegerv(unsigned int name, int *value);
void webgl2_glBindTexture(unsigned target, unsigned texture);
void webgl2_glBindVertexArray(unsigned layout);
void webgl2_set_vertex_count(unsigned count);
void webgl2_glTexParameteri(unsigned target, unsigned pname, int param);
#ifndef WEBGL2_COMPAT_IMPLEMENTATION
#define glBindTexture webgl2_glBindTexture
#define glBindVertexArray webgl2_glBindVertexArray
#define glTexParameteri webgl2_glTexParameteri
#endif
void webgl2_glDisable(unsigned int cap);
void webgl2_glDrawArrays(unsigned int mode, int first, int count);
void webgl2_glDrawElements(unsigned int mode, int count, unsigned int type, const void *indices);
void webgl2_glDrawRangeElements(unsigned int mode, unsigned int start, unsigned int end, int count, unsigned int type, const void *indices);
void webgl2_glEnable(unsigned int cap);

/* The host-layer names the Direct3D 9 device files (src/Mac/DirectX_9) call at
 * their COD2_HOSTED seams; see src/headers/cod2_host.h. */
#define Host_UploadTexture webgl2_upload_surface
#define Host_ForgetTexture webgl2_forget_material_texture
/* WebGL2 has these; the engine's GL import header does not name them. */
#ifndef GL_TEXTURE_MAX_LEVEL
#define GL_TEXTURE_MAX_LEVEL 0x813D
#endif
#ifndef GL_TEXTURE_3D
#define GL_TEXTURE_3D 0x806f
#endif

#endif

#endif
