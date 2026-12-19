#ifndef COD2_WIN_GRAPHICS_PROBE_H
#define COD2_WIN_GRAPHICS_PROBE_H

typedef enum {
    WIN_GRAPHICS_STARTING,
    WIN_GRAPHICS_D3D9_LOADED,
    WIN_GRAPHICS_ADAPTER_CHOSEN,
    WIN_GRAPHICS_DEVICE_CREATED,
    WIN_GRAPHICS_SHADERS_READY,
    WIN_GRAPHICS_FIRST_PRESENT,
    WIN_GRAPHICS_FIRST_MAP
} WinGraphicsStage;

typedef enum {
    WIN_GRAPHICS_NO_ERROR,
    WIN_GRAPHICS_D3D9_UNAVAILABLE,
    WIN_GRAPHICS_NO_USABLE_ADAPTER,
    WIN_GRAPHICS_DEVICE_REFUSED
} WinGraphicsError;

extern int Win_GraphicsProbePending;

void Win_GraphicsProbeBegin(int requestedMode);
void Win_GraphicsProbeStage(WinGraphicsStage stage);
void Win_GraphicsProbeError(WinGraphicsError error);
void Win_GraphicsProbeAdapter(void *d3d, unsigned ordinal);
void Win_GraphicsProbeRequest(const void *presentation);
void Win_GraphicsProbeDevice(void *device);
void Win_GraphicsProbeCaps(const void *caps);
void Win_GraphicsProbeMode(int activeMode, int allowedModes, int transparencyMsaa);
void Win_GraphicsProbeMapDrawn(void);
void Win_GraphicsProbePresent(int successful);

#if COD2_WIN_GRAPHICS_FIXTURES
void Win_GraphicsProbeForceFailure(int afterDevice);
#endif

#endif
