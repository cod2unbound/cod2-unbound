/* Which shaders a Mac OpenGL game draws with (issue 828).
 *
 * The original shaders come from a cache that the app's setup builds from the
 * player's own game files; COD2_MAC_SHADER_CACHE names it. Without one the
 * engine compiles approximate shaders, whose picture looks plausible but is
 * not the game: lighting, sky and water differ. That is allowed only when it
 * was chosen: by the player in setup, by the launcher's approximate mode, or
 * by a test that sets COD2_MAC_APPROXIMATE_SHADERS=1. Any other start stops
 * before it opens a window. */
#ifndef MACOS_SHADER_CHOICE_H
#define MACOS_SHADER_CHOICE_H
#include <stdlib.h>
#include <string.h>

#define MAC_SHADER_CACHE_VARIABLE "COD2_MAC_SHADER_CACHE"
#define MAC_SHADER_APPROXIMATE_VARIABLE "COD2_MAC_APPROXIMATE_SHADERS"
/* sysexits.h EX_CONFIG: the start was refused for its configuration. */
#define MAC_SHADER_REFUSED_STATUS 78
#define MAC_SHADER_TITLE_SUFFIX " (approximate shaders)"
#define MAC_SHADER_REFUSAL \
    "CoD2 Unbound: not starting: no shader cache is named, so this game would draw with approximate shaders.\n" \
    "Set " MAC_SHADER_CACHE_VARIABLE " to a shader cache built by the app's setup " \
    "(tools/macos/game_window.py and tools/macos/game-window.sh build one in a private home),\n" \
    "or set " MAC_SHADER_APPROXIMATE_VARIABLE "=1 to choose approximate shaders on purpose.\n"

/* A cache is named, so the original shaders draw. */
static inline int MacShaderChoice_CacheNamed(void)
{
    const char *cache = getenv(MAC_SHADER_CACHE_VARIABLE);
    return cache && *cache;
}

/* Approximate shaders were chosen by name. */
static inline int MacShaderChoice_ApproximateChosen(void)
{
    const char *chosen = getenv(MAC_SHADER_APPROXIMATE_VARIABLE);
    return chosen && !strcmp(chosen, "1");
}

/* The game draws with approximate shaders. */
static inline int MacShaderChoice_Approximate(void)
{
    return !MacShaderChoice_CacheNamed();
}

/* A start may go ahead: it has a cache, or approximate shaders were chosen.
 * startedByLauncher: the app's own launcher started this game, which it does
 * without a cache only in its approximate mode. */
static inline int MacShaderChoice_Allowed(int startedByLauncher)
{
    return MacShaderChoice_CacheNamed() || MacShaderChoice_ApproximateChosen() || startedByLauncher;
}
#endif
