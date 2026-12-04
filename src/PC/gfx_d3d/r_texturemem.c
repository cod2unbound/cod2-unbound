#include "common_types.h"
#include "imports.h"

extern void MacDisplay_GetVideoMemoryInfo(int *vidMemMB, int *totalVidMem);

extern unsigned char dx[];
extern refimport_t ri;

unsigned int R_AvailableTextureMemory(void)
{
    int vidMem;
    int textureMemBytes;
    unsigned int texMemInMegs;

    MacDisplay_GetVideoMemoryInfo(&vidMem, &textureMemBytes);
#ifdef __EMSCRIPTEN__
    /* The browser display adapter provides both memory sizes in bytes. */
    vidMem = (unsigned int)vidMem >> 20;
#endif

#if COD2_APPLE_SDK
    char *device = (char *)((DxGlobals *)dx)->device;
#else
    char *device = *(char **)(dx + 8);
#endif
    void **vtable = *(void ***)device;
    texMemInMegs = ((unsigned int(D3DVTCC *)(void *))vtable[4])(device) >> 20;

    if (vidMem == 0) {
        ri.Printf(0, "DirectX reports %i MB of available texture memory, but wouldn't tell available video memory.\n", texMemInMegs);
    } else {
        ri.Printf(0, "DirectX reports %i MB of video memory and %i MB of available texture memory.\n", vidMem, texMemInMegs);
        if ((unsigned int)vidMem < texMemInMegs) {
            texMemInMegs = vidMem - 16;
            ri.Printf(0, "Using video memory size to cap used texture memory at %i MB.\n", texMemInMegs);
        }
    }
    return texMemInMegs;
}
