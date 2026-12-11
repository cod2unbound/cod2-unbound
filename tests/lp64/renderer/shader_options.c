#include <assert.h>
#include <stdlib.h>
#include <string.h>
#define COD2_APPLE_SDK 1
#include "Mac/DirectX_9/lp64_shader_options.h"
#if !defined(COD2_ENGINE_ONLY)
#include "platform/macos_shader_choice.h"

/* Issue 828: approximate shaders only when chosen. */
static void choice(void)
{
    unsetenv(MAC_SHADER_CACHE_VARIABLE); unsetenv(MAC_SHADER_APPROXIMATE_VARIABLE);
    /* A bare start is refused; the launcher's own start is its approximate mode. */
    assert(MacShaderChoice_Approximate() && !MacShaderChoice_Allowed(0) && MacShaderChoice_Allowed(1));
    setenv(MAC_SHADER_APPROXIMATE_VARIABLE, "0", 1); assert(!MacShaderChoice_Allowed(0));
    setenv(MAC_SHADER_APPROXIMATE_VARIABLE, "yes", 1); assert(!MacShaderChoice_Allowed(0));
    setenv(MAC_SHADER_APPROXIMATE_VARIABLE, "", 1); assert(!MacShaderChoice_Allowed(0));
    setenv(MAC_SHADER_APPROXIMATE_VARIABLE, "1", 1);
    assert(MacShaderChoice_ApproximateChosen() && MacShaderChoice_Allowed(0) && MacShaderChoice_Approximate());
    /* An empty name is no cache. */
    unsetenv(MAC_SHADER_APPROXIMATE_VARIABLE); setenv(MAC_SHADER_CACHE_VARIABLE, "", 1);
    assert(!MacShaderChoice_CacheNamed() && !MacShaderChoice_Allowed(0));
    setenv(MAC_SHADER_CACHE_VARIABLE, "/private/home/shaders", 1);
    assert(MacShaderChoice_CacheNamed() && MacShaderChoice_Allowed(0) && !MacShaderChoice_Approximate());
    /* A cache wins over the choice: the original shaders draw. */
    setenv(MAC_SHADER_APPROXIMATE_VARIABLE, "1", 1); assert(!MacShaderChoice_Approximate());
    assert(strstr(MAC_SHADER_REFUSAL, MAC_SHADER_CACHE_VARIABLE) && strstr(MAC_SHADER_REFUSAL, MAC_SHADER_APPROXIMATE_VARIABLE "=1"));
    unsetenv(MAC_SHADER_CACHE_VARIABLE); unsetenv(MAC_SHADER_APPROXIMATE_VARIABLE);
}
#endif
int main(void)
{
#if !defined(COD2_ENGINE_ONLY)
    choice();
#endif
    unsetenv("COD2_MAC_SHADER_CACHE"); unsetenv("D3D_PROG");
    assert(!MacShader_UseCachePrograms());
    setenv("D3D_PROG", "1", 1); assert(!MacShader_UseCachePrograms());
    setenv("COD2_MAC_SHADER_CACHE", "/licensed/cache", 1);
    unsetenv("D3D_PROG"); assert(MacShader_UseCachePrograms());
    setenv("D3D_PROG", "0", 1); assert(!MacShader_UseCachePrograms());
    setenv("D3D_PROG", "1", 1); assert(MacShader_UseCachePrograms());
    setenv("COD2_MAC_SHADER_CACHE", "", 1); assert(!MacShader_UseCachePrograms());
}
