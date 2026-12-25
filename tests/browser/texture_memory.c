/* Exercise the adapter and device inputs before the renderer selects texture detail. */
#include "PC/gfx_d3d/r_texturemem.c"
#include <assert.h>
#include <stddef.h>
#include <string.h>

_Alignas(DxGlobals) unsigned char dx[sizeof(DxGlobals)];
static void *methods[5];
static struct { void **vtable; } device = {methods};
static unsigned int videoBytes, textureBytes;

void MacDisplay_GetVideoMemoryInfo(int *video, int *texture)
{
    *video = (int)videoBytes;
    *texture = (int)textureBytes;
}

static unsigned int D3DVTCC available(void *self)
{
    assert(self == &device);
    return textureBytes;
}

static void ignorePrint(int level, const char *format, ...) {}
refimport_t ri = { .Printf = ignorePrint };

static void checkBudget(unsigned int videoMB, unsigned int textureMB, unsigned int expectedMB)
{
    videoBytes = videoMB << 20;
    textureBytes = textureMB << 20;
    assert(R_AvailableTextureMemory() == expectedMB);
}

int main(void)
{
    void *self = &device;
    memcpy(dx + offsetof(DxGlobals, device), &self, sizeof(self));
    methods[4] = available;

    checkBudget(0, 256, 256);
    checkBudget(256, 256, 256);
    checkBudget(1024, 256, 256);
    /* A smaller adapter budget reserves 16 MiB before selecting a tier. */
    checkBudget(256, 512, 240);
    checkBudget(2048, 3072, 2032);
    return 0;
}
