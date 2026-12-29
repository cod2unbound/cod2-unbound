/* Native Direct3D 9 on Vulkan through DXVK's SDK headers.
 * The engine uses its own declarations for the same COM interfaces. */
#include <SDL2/SDL.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "platform/linux_dxvk.h"
#include "platform/macos_display.h"

_Static_assert(sizeof(HRESULT) == 4, "D3D9 HRESULT");
_Static_assert(sizeof(D3DPRESENT_PARAMETERS) == 64, "D3D9 presentation layout");
_Static_assert(offsetof(D3DPRESENT_PARAMETERS, hDeviceWindow) == 32, "D3D9 window offset");

extern SDL_Window *sdl_gl_window;
extern const void *Dvar_RegisterBool(const char *name, unsigned char value, unsigned short flags);
extern unsigned char Dvar_GetBool(const char *name);

static const char *videoError;

/* Use SDL for the error before the game has a usable window. A terminal
 * launch must also explain what happened when SDL has no display. */
void LinuxGraphics_Error(void)
{
    const char *message = videoError ? videoError :
        "The game could not start Vulkan graphics. Check the display mode and the Vulkan driver for your GPU.";
    fprintf(stderr, "%s\n", message);
    const char *quiet = SDL_getenv("COD2_SETUP_NONINTERACTIVE");
    if ((!quiet || strcmp(quiet, "1")) && SDL_WasInit(SDL_INIT_VIDEO))
        SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "Graphics initialization failed", message, sdl_gl_window);
}

void *Win_D3D9_Direct3DCreate9(void)
{
    /* DXVK enumerates monitors before the renderer chooses a window size. */
    if (SDL_setenv("DXVK_WSI_DRIVER", "SDL3", 1) != 0 || MacDisplay_Initialize() != 0) {
        videoError = "No video display is available. Start the game in an X11 or Wayland desktop session.";
        fprintf(stderr, "Could not initialize the video display: %s\n", SDL_GetError());
        return NULL;
    }
    extern const char *LinuxVulkan_CheckDriver(void);
    videoError = LinuxVulkan_CheckDriver();
    if (videoError)
        return NULL;
    extern IDirect3D9 *LinuxDXVK_Create(void);
    IDirect3D9 *d3d = LinuxDXVK_Create();
    if (!d3d || !IDirect3D9_GetAdapterCount(d3d)) {
        if (d3d)
            IDirect3D9_Release(d3d);
        videoError = "No compatible Vulkan graphics driver was found. The driver may be missing or too old. "
                     "Install or update the 64-bit Vulkan driver for your GPU, then restart the game.";
        return NULL;
    }
    videoError = NULL;
    return d3d;
}

void Win_D3D9_DetectVideoCard(int limit, char *description)
{
    if (limit <= 0)
        return;
    IDirect3D9 *d3d = Win_D3D9_Direct3DCreate9();
    /* This is the first graphics check, before CoD2x reads the machine
     * identity. Report a refusal here, without retrying during renderer init. */
    if (!d3d) {
        extern void Sys_DirectXFatalError(void);
        Sys_DirectXFatalError();
        return;
    }
    D3DADAPTER_IDENTIFIER9 adapter;
    const char *name = "Vulkan adapter unavailable";
    if (SUCCEEDED(IDirect3D9_GetAdapterIdentifier(d3d, D3DADAPTER_DEFAULT, 0, &adapter)))
        name = adapter.Description;
    snprintf(description, limit, "%s", name);
    IDirect3D9_Release(d3d);
}

void *Win_D3D9_PrepareWindow(int width, int height, int fullscreen, int refresh)
{
    static int appliedWidth, appliedHeight, appliedMode, appliedRefresh;
    Dvar_RegisterBool("r_borderless", 1, 0x1001);
    int mode = !fullscreen ? MAC_WINDOWED : Dvar_GetBool("r_borderless") ? MAC_BORDERLESS : MAC_FULLSCREEN;
    if (mode != MAC_FULLSCREEN)
        refresh = 0;
    if (!sdl_gl_window || width != appliedWidth || height != appliedHeight ||
        mode != appliedMode || refresh != appliedRefresh) {
        MacPlatform_ConfigureWindow(width, height, mode, refresh);
        if (!MacDisplay_CreateD3D9Window()) {
            videoError = "The desktop could not open a Vulkan window. Check the display mode and Vulkan surface support.";
            fprintf(stderr, "Could not create the Vulkan window: %s\n", SDL_GetError());
            return NULL;
        }
        videoError = NULL;
        appliedWidth = width;
        appliedHeight = height;
        appliedMode = mode;
        appliedRefresh = refresh;
    }
    return sdl_gl_window;
}

/* The renderer describes the back buffer in 32-bit words. SDL owns mode
 * switches, including the fullscreen transition on a device reset. */
void Win_D3D9_PresentParameters(const int *words, void *window, void *out)
{
    D3DPRESENT_PARAMETERS *present = out;
    memset(present, 0, sizeof(*present));
    present->BackBufferWidth = words[0];
    present->BackBufferHeight = words[1];
    present->BackBufferFormat = (D3DFORMAT)words[2];
    present->BackBufferCount = words[3];
    present->MultiSampleType = (D3DMULTISAMPLE_TYPE)words[4];
    present->MultiSampleQuality = words[5];
    present->SwapEffect = (D3DSWAPEFFECT)words[6];
    present->hDeviceWindow = (HWND)window;
    present->Windowed = 1;
    /* R_InitRenderTargets supplies the depth surface bound by RB_SetRenderTarget.
     * Asking DXVK for another one wastes a full-size allocation on every reset. */
    present->EnableAutoDepthStencil = FALSE;
    present->AutoDepthStencilFormat = (D3DFORMAT)words[8];
    present->Flags = words[9];
    present->PresentationInterval = words[11];
}

unsigned Win_D3D9_MultisampleLevels(void *d3dInterface, unsigned adapter, int windowed,
                                   int samples, unsigned *colorLevelCount)
{
    IDirect3D9 *d3d = d3dInterface;
    D3DMULTISAMPLE_TYPE type = (D3DMULTISAMPLE_TYPE)samples;
    DWORD color = 0, depth = 0;

    *colorLevelCount = 0;
    if (FAILED(IDirect3D9_CheckDeviceMultiSampleType(
            d3d, adapter, D3DDEVTYPE_HAL, D3DFMT_A8R8G8B8, windowed, type, &color)))
        return 0;
    *colorLevelCount = color;
    if (FAILED(IDirect3D9_CheckDeviceMultiSampleType(
            d3d, adapter, D3DDEVTYPE_HAL, D3DFMT_D24S8, windowed, type, &depth)))
        return 0;
    /* Both surfaces take the same zero-based quality index. */
    return color < depth ? color : depth;
}

HRESULT Win_D3D9_CreateGpuFence(void *deviceObject, void **out)
{
    IDirect3DDevice9 *device = deviceObject;
    IDirect3DQuery9 *query = NULL;
    HRESULT result = IDirect3DDevice9_CreateQuery(device, D3DQUERYTYPE_EVENT, &query);
    *out = query;
    return result;
}

void Win_D3D9_ReleaseGpuFence(void *queryObject)
{
    IDirect3DQuery9 *query = queryObject;
    if (query)
        IDirect3DQuery9_Release(query);
}

int Win_D3D9_IssueGpuFence(void *queryObject)
{
    IDirect3DQuery9 *query = queryObject;
    return SUCCEEDED(IDirect3DQuery9_Issue(query, D3DISSUE_END));
}

int Win_D3D9_GpuFencePending(void *queryObject)
{
    IDirect3DQuery9 *query = queryObject;
    /* A lost device or another error ends the wait, as does completion. */
    return IDirect3DQuery9_GetData(query, NULL, 0, D3DGETDATA_FLUSH) == S_FALSE;
}
