#ifndef COD2X_FEATURES_H
#define COD2X_FEATURES_H

#include <limits.h>
#include <stddef.h>
#include <math.h>

#if (defined(__EMSCRIPTEN__) || (defined(COD2_X64) && COD2_X64)) && defined(COD2_CODX) && COD2_CODX
#define COD2X_HUD_CONTROLS 1
void Cod2x_InitHudControls(void);
void Cod2x_InitCompassControls(void);
void Cod2x_InitMessageControls(void);
void Cod2x_RegisterProcessedList(void);
/* The browser build's share of Cod2x_FeaturesInit. */
void Cod2x_InitClientControls(void);
#endif

void Cod2x_FeaturesInit(void);
void Cod2x_FeaturesFrame(int active, int demo);
void Cod2x_FeaturesClientState(int state);
void Cod2x_FeaturesUpdateFrame(void);
void Cod2x_FeaturesRenderer(void);
/* cod2x_vmix.c */
void Cod2x_VmixInit(void);
void Cod2x_VmixFrame(int clientState);
/* Extended codes and name rules apply in menus and on revision-7 servers. */
int Cod2x_TextEnabled(void);
int Cod2x_TextCode(const char *p, char *code);
int Cod2x_IsStyleCode(char code);
int Cod2x_ConsoleCode(const char *text, int *color);
#if defined(COD2_X64) || (defined(__EMSCRIPTEN__) && defined(COD2_CODX) && COD2_CODX)
/* con_printDoubleColors (CoD2x 1.4.6.8 drawing.cpp): 0 takes the colour codes out of the
   killfeed's text instead of colouring it. Always 1 for a later revision, which has none. */
int Cod2x_PrintDoubleColors(void);
#endif
#if defined(COD2_X64)
/* r_autopriority (Windows 1.3, kept by CoD2x 1.4.6.8 window.cpp): the game runs in the
   background while its window is not in front. */
void Cod2x_FocusPriority(int focused);
#endif
int Cod2x_ShadeColor(char code, float *rgb);
/* The one CoD2x code stripper, shared with the server (cod2x_server.c). */
void SV_Cod2xStripTextCodes(const char *text, char *out, size_t size);
void Cod2x_StripChatName(char *line);
int Cod2x_EscapeChatPlaceholder(const char *text, char *out, size_t size);
const char *Cod2x_ResolveDoubleColors(const char *text, char *buffer, size_t size);
/* cl_hideServerIp: updated once a frame with the connected server's info (NULL when not connected). */
void Cod2x_HideServerIpFrame(const char *serverinfo);
int Cod2x_HideServerIp(void);
const char *Cod2x_HideIpText(const char *text, char *buffer, size_t size);
const short *Cod2x_HideIpCells(const short *cells, int count, short *buffer, int size);
/* A CoD2x web URL, or its local stand-in in tests (COD2X_TEST_SERVICE_URL). */
/* zPAM IWDs from CoD2x's web site: 1 and the URL when remoteName should be fetched there. */
int Cod2x_ZpamDirectURL(const char *remoteName, int wwwDownload, char *url, size_t size);
int Cod2x_ZpamDirectActive(void);
const char *Cod2x_ZpamDirectRemote(void);
#if defined(COD2_CODX_147) && COD2_CODX_147
void Cod2x_ZpamJoined(void);
#endif
void Cod2x_ZpamDirectEnd(int cancelled);
/* The update prompt's "getautoupdate" menu command. */
void Cod2x_UpdateConfirmed(void);
/* Startup boundary retained for the filesystem; archive setup belongs to the launcher. */
void Cod2x_IwdStartup(const char *base);
void Cod2x_IwdFrame(int state);
/* fs_processedList: the IWD decisions of this file-system start and of the one before. */
void Cod2x_IwdLogRotate(void);
void Cod2x_IwdLogDirectory(const char *directory, const char *basepath, const char *game, int version,
                           const char *names);
void Cod2x_IwdLogFile(const char *directory, const char *file, int reason);
/* cg_gameMessageOffsetX/Y and cg_gameMessageScale applied to the game messages' position and line height. */
void Cod2x_GameMessageLayout(int *x, int *y, int *charHeight, float *scale);
int Cod2x_ThirdPersonMode(void);
int Cod2x_DebugBullets(void);
int Cod2x_DrawSpectatedName(void);
int Cod2x_DrawCompass(void);
void Cod2x_CompassOffset(float *x, float *y);
int Cod2x_FeaturesDemo(void);
void CG_Cod2xRadarInit(void);
void CG_Cod2xRadarFrame(void);
void CG_Cod2xRadarDraw(void);

static inline int Cod2x_StepInt(int value, int direction)
{
    if ((direction > 0 && value == INT_MAX) || (direction < 0 && value == INT_MIN))
        return value;
    return value + (direction > 0 ? 1 : -1);
}

static inline float Cod2x_StepFloat(float value, int direction)
{
    return value + (direction > 0 ? 1.0f : -1.0f);
}

static inline int Cod2x_NextConsoleChar(const char **text, int fixedColor, int doubleColors, int *color)
{
    const char *cursor = *text;
    while (*cursor) {
        if (*cursor == '^') {
            if (!doubleColors) {
                int carets = 0;
                do {
                    ++carets;
                    ++cursor;
                } while (*cursor == '^');
                while (carets-- > 0 && *cursor >= '0' && *cursor <= '9')
                    ++cursor;
                continue;
            }
            if (cursor[1] >= '0' && cursor[1] <= '9') {
                if (fixedColor < 0)
                    *color = cursor[1] - '0';
                cursor += 2;
                continue;
            }
        }
        {
            unsigned char ch = (unsigned char)*cursor++;
            if (ch == '\r' || ch == '\n')
                continue;
            *text = cursor;
            return ch;
        }
    }
    *text = cursor;
    return -1;
}

static inline void Cod2x_OrbitView(const float origin[3], float angles[3], float range, float orbit, float view[3])
{
    const float radians = 0.017453292519943295f;
    float pitch, yaw;
    angles[0] *= 0.5f;
    angles[1] -= orbit;
    pitch = angles[0] * radians;
    yaw = angles[1] * radians;
    view[0] = origin[0] - range * cosf(pitch) * cosf(yaw);
    view[1] = origin[1] - range * cosf(pitch) * sinf(yaw);
    view[2] = origin[2] + 8.0f + range * sinf(pitch);
    angles[0] *= 1.2f;
}

static inline int Cod2x_RadarCalibrate(const float world1[2], const float world2[2],
                                     const float image1[2], const float image2[2],
                                     float *scale, float *offsetX, float *offsetY)
{
    float dx = world2[0] - world1[0], dy = world2[1] - world1[1];
    float ix = image2[0] - image1[0], iy = image2[1] - image1[1];
    float distance = sqrtf(dx * dx + dy * dy);
    if (distance <= 0 || !isfinite(distance))
        return 0;
    *scale = sqrtf(ix * ix + iy * iy) / (4.0f * distance);
    *offsetX = image1[0] * 0.25f - world1[0] * *scale;
    *offsetY = image1[1] * 0.25f + world1[1] * *scale - 100.0f;
    return isfinite(*scale) && isfinite(*offsetX) && isfinite(*offsetY) && *scale > 0;
}

static inline void Cod2x_RadarPoint(float worldX, float worldY, float entityScale,
                                 float entityOffsetX, float entityOffsetY, float scale,
                                 float radarX, float radarY, float imageOffsetX, float imageOffsetY,
                                 int rotation, float *x, float *y)
{
    float factor = scale * 2.0f;
    float centerX = radarX + 50.0f * factor, centerY = radarY + 50.0f * factor;
    float px = radarX + (worldX * entityScale + entityOffsetX) * factor - centerX;
    float py = radarY + (-worldY * entityScale + entityOffsetY + 100.0f) * factor - centerY;
    switch (rotation) {
    case 90: *x = -py; *y = px; break;
    case -90: *x = py; *y = -px; break;
    case 180: case -180: *x = -px; *y = -py; break;
    default: *x = px; *y = py; break;
    }
    *x += centerX + imageOffsetX;
    *y += centerY + imageOffsetY;
}

#endif
