#ifndef R_COD2X_XRAY_H
#define R_COD2X_XRAY_H
#include "PC/cgame_mp/cg_cod2x_spectator.h"
#if defined(COD2_CODX_147) && COD2_CODX_147
#if COD2X_SPECTATOR && (COD2_WIN32_D3D9 || COD2_LINUX_D3D9)
#define COD2X_XRAY_D3D9 1
void R_Cod2xXrayIndexed(void *device, const GfxDrawPrimArgs *args, unsigned count);
#endif
#endif
#if COD2X_SPECTATOR && (defined(__APPLE__) || COD2X_XRAY_D3D9)
#define COD2X_XRAY_RENDER 1
enum { GFX_CMD_COD2X_XRAY = 35, GFX_CMD_COD2X_HEAD = 36 };
typedef struct { GfxCmdHeader header; Cod2xXraySettings settings; } GfxCmdCod2xXray;
typedef struct { GfxCmdHeader header; int operation; float point[3]; } GfxCmdCod2xHead;
void R_AddCmdCod2xXray(void);
int R_AddCmdCod2xHead(int operation, const float *point);
void R_Cod2xXraySettings(const Cod2xXraySettings *settings);
void R_Cod2xXrayBegin(GfxDrawSurf *surfaces, int count, int technique, int order);
void R_Cod2xXrayEnd(void);
void R_Cod2xXrayDraw(unsigned int first, unsigned int last, unsigned int count, const void *indices,
                    const void *renderTarget);
int R_Cod2xHeadAvailable(void);
void R_Cod2xHeadCommand(int operation, const float *point);
void R_Cod2xXrayRelease(void);
#endif
#endif
