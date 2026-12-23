#include "common_types.h"
#include "imports.h"
#include "headers/PC/cgame_mp/cg_local.h"
#include "cg_demo_bar.h"
#include <stdlib.h>
#include <string.h>
#if COD2_APPLE_SDK
#if COD2_APPLE_SDK
#include "PC/universal/win_sort.h"
#endif
#endif

extern float floorf(float x);

extern int CL_GetKeyCatchers(void);
extern Bool CL_GetDisplayHUDWithKeycatchUI(void);
extern float GetRealHeightFromVirtualHeight(float height);
extern float CL_NormalizedTextScale(FontHandle font, float fontScale);
extern void CalcScreenPlacement(float *x, float *y, float *scaleX, float *scaleY, int vertAlign, int horzAlign);
extern void CL_DrawTextPhysical(const char *text, int maxChars, FontHandle font, float x, float y, float scaleX, float scaleY, const float *color, int style);
extern void CL_DrawStretchPicPhysical(float x, float y, float w, float h, float s0, float t0, float s1, float t1, const float *color, Material *material);
extern void CG_DrawRotatedPicPhysical(float x, float y, float w, float h, float angle, const float *color, Material *material);

extern void CL_DrawSprite(Material *material, const byte *rgbaColor, const vec_t *pos,
                          float radius, float minScreenRadius, int renderFxFlags);
extern FontHandle UI_GetFontHandle(int scriptIndex, float fontScale);
extern int UI_TextWidth(const char *text, int maxChars, FontHandle font, float fontScale);
extern int UI_TextHeight(FontHandle font, float fontScale);
extern void CG_SafeTranslateHudElemString(int label, char *dst);
extern qboolean CG_ServerMaterialName(int index, char *materialName, int maxLen);
extern MaterialHandle CL_RegisterMaterial(const char *name, int imageTrack);
extern MaterialHandle CL_RegisterMaterialNoMip(const char *name, int imageTrack);
extern const char *CL_GetConfigString(int index);
extern void I_strncpyz(char *dest, const char *src, int destsize);
extern void I_strncat(char *dest, int maxlen, const char *src);
extern const char *va(const char *format, ...);
extern const float AngleNormalize360(const float angle);

Bool CG_AreHudElemsHidden(void);
float CG_AlignHudElemX(int alignOrg, float x, float width);
float CG_AlignHudElemY(int alignOrg, float y, float height);
int compare_hudelems(const inflate_huft *pe0, const inflate_huft *pe1);
static void CG_DrawHudElemString(const char *text, const hudelem_t *elem, cg_hudelem_t *cghe);
static void CG_GetHudElemInfo(const hudelem_t *elem, cg_hudelem_t *cghe, char *hudElemString);
void CG_Draw2dHudElems(qboolean foreground);
void CG_Draw3dHudElems(void);

static inline __attribute__((always_inline)) char *cg_base(void)
{
    return (char *)cg;
}

static int cg_time(void)
{
    return cg->time;
}

static char *cg_snap(void)
{
#if defined(COD2_X64)
    return (char *)cg->nextSnap;
#else
    return (char *)cg->snap;
#endif
}

static float clamp01(float val)
{
    if (val < 0.0f)
        return 0.0f;
    if (val > 1.0f)
        return 1.0f;
    return val;
}

static float CG_GetDimValue(int dimVal, float fontHeight)
{
    if (dimVal == 0)
        return fontHeight;
    return (float)dimVal;
}

static float CG_GetMoveLerpFactor(const hudelem_t *elem)
{
    int moveTime = elem->moveTime;
    if (moveTime <= 0)
        return 1.0f;
    int serverTime = cg_time();
    int elapsed = serverTime - elem->moveStartTime;
    if (elapsed <= 0)
        return 0.0f;
    if (moveTime > elapsed) {
        float frac = (float)elapsed / (float)moveTime;
        return frac;
    }
    return 1.0f;
}

static float CG_AlignX(int alignOrg, float x, float width)
{
    int xAlign = (alignOrg >> 2) & 3;
    switch (xAlign) {
    case 1:
        return x + width * -0.5f;
    case 2:
        return x - width;
    default:
        return x;
    }
}

static float CG_AlignY(int alignOrg, float y, float height)
{
    int yAlign = alignOrg & 3;
    switch (yAlign) {
    case 1:
        return y + height * -0.5f;
    case 2:
        return y - height;
    default:
        return y;
    }
}

Bool CG_AreHudElemsHidden(void)
{
    char *base = cg_base();
    int val = ((cg_t *)base)->drawHud;
    if (!val) {
        return 1;
    }
    if (!(CL_GetKeyCatchers() & 8)) {
        return 0;
    }
    if (!CL_GetDisplayHUDWithKeycatchUI())
        return 1;
    return 0;
}

float CG_AlignHudElemX(int alignOrg, float x, float width)
{
    int xAlign = (alignOrg >> 2) & 3;
    switch (xAlign) {
    case 1:
        return x + width * -0.5f;
    case 2:
        return x - width;
    default:
        return x;
    }
}

float CG_AlignHudElemY(int alignOrg, float y, float height)
{
    int yAlign = alignOrg & 3;
    switch (yAlign) {
    case 1:
        return y + height * -0.5f;
    case 2:
        return y - height;
    default:
        return y;
    }
}

int compare_hudelems(const inflate_huft *pe0, const inflate_huft *pe1)
{
    const hudelem_t *e0 = *(const hudelem_t **)pe0;
    const hudelem_t *e1 = *(const hudelem_t **)pe1;
    float delta = e0->sort - e1->sort;
    if (delta < 0.0f) {
        return -1;
    }
    if (delta > 0.0f) {
        return 1;
    }
    return 0;
}

static const char *CG_FormatTimerString(const hudelem_t *elem, int isTenths)
{
    int serverTime = cg_time();
    int msec;
    int hours, minutes, seconds, tenths;

    switch (elem->type) {
#if defined(COD2_X64)
    case HE_TYPE_TIMER_DOWN:
        msec = elem->time - serverTime + 999;
        break;
    case HE_TYPE_TENTHS_TIMER_DOWN:
        msec = elem->time - serverTime + 99;
        break;
#else
    case HE_TYPE_TIMER_DOWN:
    case HE_TYPE_TENTHS_TIMER_DOWN:
        msec = elem->time - serverTime + 999;
        break;
#endif
    case HE_TYPE_CLOCK_DOWN:
        msec = elem->time - serverTime + 99;
        break;
    case HE_TYPE_TIMER_UP:
    case HE_TYPE_TENTHS_TIMER_UP:
        msec = serverTime - elem->time;
        break;
    case HE_TYPE_CLOCK_UP:
        msec = serverTime - elem->time;
        break;
    default:
        return NULL;
    }

    if (isTenths) {

        if (msec < 0) {
            hours = 0;
            minutes = 0;
            seconds = 0;
            tenths = 0;
        } else {
            int total = msec / 100;
            hours = total / 36000;
            int rem = total - hours * 36000;
            minutes = rem / 600;
            rem = rem - minutes * 600;
            seconds = rem / 10;
            tenths = rem - seconds * 10;
        }
        if (hours) {
            return va("%i:%02i:%02i.%i", hours, minutes, seconds, tenths);
        } else {
            return va("%i:%02i.%i", minutes, seconds, tenths);
        }
    } else {

        if (msec < 0) {
            hours = 0;
            minutes = 0;
            seconds = 0;
        } else {
            int total = msec / 1000;
            hours = total / 3600;
            int rem = total - hours * 3600;
            minutes = rem / 60;
            seconds = rem - minutes * 60;
        }
        if (hours) {
            return va("%i:%02i:%02i", hours, minutes, seconds);
        } else {
            return va("%i:%02i", minutes, seconds);
        }
    }
}

static float CG_GetWidth(const hudelem_t *elem, float fontHeight)
{
    float width = CG_GetDimValue(elem->width, fontHeight);
    int scaleTime = elem->scaleTime;
    if (scaleTime > 0) {
        int serverTime = cg_time();
        int elapsed = serverTime - elem->scaleStartTime;
        if (scaleTime > elapsed) {
            float toWidth = CG_GetDimValue(elem->fromWidth, fontHeight);
#if defined(COD2_X64)
            float lerp = (1.0f / (float)scaleTime) * (float)elapsed;
#else
            float lerp = (float)elapsed / (float)scaleTime;
#endif
            lerp = clamp01(lerp);
            width = (width - toWidth) * lerp + toWidth;
        }
    }
    return width;
}

static float CG_GetHeight(const hudelem_t *elem, float fontHeight)
{
    float height = CG_GetDimValue(elem->height, fontHeight);
    int scaleTime = elem->scaleTime;
    if (scaleTime > 0) {
        int serverTime = cg_time();
        int elapsed = serverTime - elem->scaleStartTime;
        if (scaleTime > elapsed) {
            float toHeight = CG_GetDimValue(elem->fromHeight, fontHeight);
#if defined(COD2_X64)
            float lerp = (1.0f / (float)scaleTime) * (float)elapsed;
#else
            float lerp = (float)elapsed / (float)scaleTime;
#endif
            lerp = clamp01(lerp);
            height = (height - toHeight) * lerp + toHeight;
        }
    }
    return height;
}

static void CG_DrawHudElemString(const char *text, const hudelem_t *elem, cg_hudelem_t *cghe)
{
    if (!text || !text[0] || !cghe->font) {
        return;
    }

    float negHeight = -(cghe->height - cghe->fontHeight);

    float moveLerp = CG_GetMoveLerpFactor(elem);
    float yPos;
    if (moveLerp == 1.0f) {
        yPos = cghe->y;
        yPos = CG_AlignY(elem->alignOrg, yPos, negHeight);
    } else {

        float fromY = cghe->y;
        float toY = cghe->y;

        int fromYAlign = elem->fromAlignOrg & 3;
        if (fromYAlign == 1)
            fromY = fromY + negHeight * -0.5f;
        else if (fromYAlign == 2)
            fromY = fromY - negHeight;

        int yAlign = elem->alignOrg & 3;
        if (yAlign == 1)
            toY = toY + negHeight * -0.5f;
        else if (yAlign == 2)
            toY = toY - negHeight;

#if defined(COD2_X64)
        yPos = (fromY - toY) * moveLerp + fromY;
#else
        yPos = (toY - fromY) * moveLerp + fromY;
#endif
    }

    float scaleX, scaleY;
    float scale = CL_NormalizedTextScale(cghe->font, cghe->fontScale);
    scaleX = scale;
    scaleY = scale;

    float dummyX = 0.0f;
    float dummyY = 0.0f;
    int alignScreen = elem->alignScreen;
#if defined(COD2_X64)
    CalcScreenPlacement(&dummyX, &dummyY, &scaleX, &scaleY, (alignScreen >> 3) & 7, alignScreen & 7);
#else
    CalcScreenPlacement(&dummyX, &dummyY, &scaleX, &scaleY, alignScreen & 7, (alignScreen >> 3) & 7);
#endif

#if defined(COD2_X64)
    dummyX = 0.0f;
    dummyY = 0.0f;
#endif
    float dx = 0.0f;
    float dy = cghe->fontHeight;
#if defined(COD2_X64)
    CalcScreenPlacement(&dummyX, &dummyY, &dx, &dy, (alignScreen >> 3) & 7, alignScreen & 7);
#else
    CalcScreenPlacement(&dummyX, &dummyY, &dx, &dy, alignScreen & 7, (alignScreen >> 3) & 7);
#endif

    CL_DrawTextPhysical(text, 0x7fffffff, cghe->font, cghe->x, yPos + dy, scaleX, scaleY, cghe->color, 3);
}

#if defined(COD2_X64)
static void CG_GetHudElemInfo(const hudelem_t *elem, cg_hudelem_t *cghe, char *hudElemString)
{
    const char *strResult;
    int fontIndex;

    cghe->font = 0;
    cghe->fontHeight = 0.0f;

    switch (elem->font) {
    case 0:
        cghe->fontScale = 0.25f * elem->fontScale;
        fontIndex = 0;
        break;
    case 1:
        cghe->fontScale = 0.5f * elem->fontScale;
        fontIndex = 4;
        break;
    case 2:
        cghe->fontScale = 0.3333333432674408f * elem->fontScale;
        fontIndex = 5;
        break;
    default:
        cghe->fontScale = 0.25f * elem->fontScale;
        fontIndex = 0;
        break;
    }
    cghe->font = UI_GetFontHandle(fontIndex, cghe->fontScale);
    if (!cghe->font && fontIndex != 0) {
        cghe->font = UI_GetFontHandle(0, cghe->fontScale);
    }
    if (cghe->font) {
        cghe->fontHeight = (float)UI_TextHeight(cghe->font, cghe->fontScale);
    }

    cghe->hudElemLabel[0] = 0;

    if (elem->label) {
        CG_SafeTranslateHudElemString(elem->label, cghe->hudElemLabel);
    }

    cghe->hudElemText[0] = 0;
    strResult = NULL;

    switch (elem->type) {
    case HE_TYPE_TEXT:

        if (elem->text) {
            CG_SafeTranslateHudElemString(elem->text, cghe->hudElemText);
        }
        break;
    case HE_TYPE_VALUE: {

        double val = (double)elem->value;
        strResult = va("%g", val);
        break;
    }
    case HE_TYPE_PLAYERNAME: {

#if COD2_APPLE_SDK
        int idx = (int)(__builtin_rintf(elem->value));
#else
        int idx = (int)(floorf(elem->value + 0.5f));
#endif
        if (idx > 63)
            break;

        if (idx < 0)
            break;
        I_strncpyz(cghe->hudElemText, cg->bgs.clientinfo[idx].name, 256);
        break;
    }
    case HE_TYPE_MAPNAME:
        strResult = CL_GetConfigString(0x13);
        break;
    case HE_TYPE_GAMETYPE:
        strResult = CL_GetConfigString(0x14);
        break;
    case HE_TYPE_MATERIAL:
        break;
    case HE_TYPE_TIMER_DOWN:
    case HE_TYPE_TIMER_UP:
        strResult = CG_FormatTimerString(elem, 0);
        break;
    case HE_TYPE_TENTHS_TIMER_DOWN:
    case HE_TYPE_TENTHS_TIMER_UP:
        strResult = CG_FormatTimerString(elem, 1);
        break;
    default:
        break;
    }

    if (strResult) {
        I_strncpyz(cghe->hudElemText, strResult, 256);
    }

    cghe->labelWidth = 0.0f;
    if (cghe->hudElemLabel[0] && cghe->hudElemText[0]) {

        int outIdx = 0;
        int labelIdx = 0;

        while (outIdx < 255) {
            char ch = cghe->hudElemLabel[labelIdx];
            if (ch == 0)
                break;
            if (ch == '&') {
                if (cghe->hudElemLabel[labelIdx + 1] == '&' && cghe->hudElemLabel[labelIdx + 2] == '1') {
                    labelIdx += 3;
                    break;
                }
            }
            hudElemString[outIdx++] = ch;
            labelIdx++;
        }

        if (outIdx <= 254) {
            int textIdx = 0;
            while (outIdx < 255 && cghe->hudElemText[textIdx]) {
                hudElemString[outIdx++] = cghe->hudElemText[textIdx++];
            }
        }

        if (outIdx <= 254) {
            while (outIdx < 255 && cghe->hudElemLabel[labelIdx]) {
                hudElemString[outIdx++] = cghe->hudElemLabel[labelIdx++];
            }
        }

        if (outIdx > 255)
            outIdx = 255;
        hudElemString[outIdx] = 0;

        memcpy(cghe->hudElemText, hudElemString, 256);

        cghe->textWidth = (float)UI_TextWidth(cghe->hudElemText, 0, cghe->font, cghe->fontScale);
        cghe->hudElemLabel[0] = 0;
        cghe->labelWidth = 0.0f;
    } else if (cghe->hudElemLabel[0] && !cghe->hudElemText[0]) {

        cghe->labelWidth = (float)UI_TextWidth(cghe->hudElemLabel, 0, cghe->font, cghe->fontScale);
    }

    if (cghe->hudElemText[0]) {
        cghe->textWidth = (float)UI_TextWidth(cghe->hudElemText, 0, cghe->font, cghe->fontScale);
    } else {
        cghe->textWidth = 0.0f;
    }

    {
        unsigned type = (unsigned)elem->type;
        int typeMask = type <= 13 ? 1 << type : 0;
        if (typeMask & 0x7be)
            cghe->width = cghe->labelWidth + cghe->textWidth;
        else if (typeMask & 0x1840)
            cghe->width = CG_GetWidth(elem, cghe->fontHeight) + cghe->labelWidth;
        else if (typeMask & 0x2000)
            cghe->width = (float)elem->width;
        else
            cghe->width = 0.0f;

        if (typeMask & 0x7be) {
            cghe->height = cghe->fontHeight;
        } else if (typeMask & 0x2040) {
            float height = (float)elem->height;
            cghe->height = height > cghe->fontHeight ? height : cghe->fontHeight;
        } else if (typeMask & 0x1800) {
            float height = CG_GetHeight(elem, cghe->fontHeight);
            cghe->height = height > cghe->fontHeight ? height : cghe->fontHeight;
        } else {
            cghe->height = 0.0f;
        }
    }

    cghe->z = elem->z;

    {
        float moveLerp = CG_GetMoveLerpFactor(elem);

        if (moveLerp == 1.0f) {

            float x = elem->x;
            float y = elem->y;
            float width = cghe->width;
            float height = cghe->height;

            x = CG_AlignX(elem->alignOrg, x, width);
            y = CG_AlignY(elem->alignOrg, y, height);

            cghe->x = x;
            cghe->y = y;

            float dummyWidth = 0.0f;
            float dummyHeight = 0.0f;
            int alignScreen = elem->alignScreen;
            CalcScreenPlacement(&cghe->x, &cghe->y, &dummyWidth, &dummyHeight, (alignScreen >> 3) & 7, alignScreen & 7);
        } else {

            float width = cghe->width;
            float height = cghe->height;

            float fromX = elem->fromX;
            float fromY = elem->fromY;
            fromX = CG_AlignX(elem->fromAlignOrg, fromX, width);
            fromY = CG_AlignY(elem->fromAlignOrg, fromY, height);

            float dummyWidth = 0.0f;
            float dummyHeight = 0.0f;
            int fromAlignScreen = elem->fromAlignScreen;
            CalcScreenPlacement(&fromX, &fromY, &dummyWidth, &dummyHeight, (fromAlignScreen >> 3) & 7, fromAlignScreen & 7);

            float toX = elem->x;
            float toY = elem->y;
            toX = CG_AlignX(elem->alignOrg, toX, width);
            toY = CG_AlignY(elem->alignOrg, toY, height);

            dummyWidth = 0.0f;
            dummyHeight = 0.0f;
            int alignScreen = elem->alignScreen;
            CalcScreenPlacement(&toX, &toY, &dummyWidth, &dummyHeight, (alignScreen >> 3) & 7, alignScreen & 7);

            cghe->x = fromX + (toX - fromX) * moveLerp;
            cghe->y = fromY + (toY - fromY) * moveLerp;
        }

        if (moveLerp == 1.0f) {
#if COD2_APPLE_SDK
            /* Windows 1.3 rounds here with fistp(x + 2^-30) (0x4dd1ab). Direct3D
             * leaves the FPU in single precision, where the bias is lost, so an
             * exact half goes to the even pixel: an element at 22.5 is drawn at
             * 22. Mac 1.3 rounded halves up, one pixel lower or further right. */
            cghe->x = __builtin_rintf(cghe->x);
            cghe->y = __builtin_rintf(cghe->y);
#else
            cghe->x = (float)(int)floorf(cghe->x + 0.5f);
            cghe->y = (float)(int)floorf(cghe->y + 0.5f);
#endif
        }
    }

    {
        int serverTime = cg_time();
        int fadeElapsed = serverTime - elem->fadeStartTime;
        int fadeTime = elem->fadeTime;

        if (fadeTime > 0 && fadeTime > fadeElapsed) {

            float lerp;
            if (fadeElapsed <= 0) {
                lerp = 0.0f;
            } else {
                lerp = (float)fadeElapsed / (float)fadeTime;
            }

            byte *fromColor = (byte *)&elem->fromColor;
            byte *toColor = (byte *)&elem->color;

            cghe->color[0] = ((float)(int)fromColor[0] + (float)((int)toColor[0] - (int)fromColor[0]) * lerp) * (1.0f / 255.0f);
            cghe->color[1] = ((float)(int)fromColor[1] + (float)((int)toColor[1] - (int)fromColor[1]) * lerp) * (1.0f / 255.0f);
            cghe->color[2] = ((float)(int)fromColor[2] + (float)((int)toColor[2] - (int)fromColor[2]) * lerp) * (1.0f / 255.0f);
            cghe->color[3] = ((float)(int)fromColor[3] + (float)((int)toColor[3] - (int)fromColor[3]) * lerp) * (1.0f / 255.0f);
        } else {

            byte *color = (byte *)&elem->color;
            cghe->color[0] = (float)(int)color[0] * (1.0f / 255.0f);
            cghe->color[1] = (float)(int)color[1] * (1.0f / 255.0f);
            cghe->color[2] = (float)(int)color[2] * (1.0f / 255.0f);
            cghe->color[3] = (float)(int)color[3] * (1.0f / 255.0f);
        }
    }
}
#else
static void CG_GetHudElemInfo(const hudelem_t *elem, cg_hudelem_t *cghe, char *hudElemString)
{
    const char *strResult;
    int fontIndex;

    cghe->font = 0;
    cghe->fontHeight = 0.0f;

    switch (elem->font) {
    case 0:
        cghe->fontScale = 0.25f * elem->fontScale;
        fontIndex = 0;
        break;
    case 1:
        cghe->fontScale = 0.5f * elem->fontScale;
        fontIndex = 4;
        break;
    case 2:
        cghe->fontScale = 0.3333333f * elem->fontScale;
        fontIndex = 5;
        break;
    default:
        cghe->fontScale = 0.25f * elem->fontScale;
        fontIndex = 0;
        break;
    }
    cghe->font = UI_GetFontHandle(fontIndex, cghe->fontScale);
    if (!cghe->font && fontIndex != 0) {
        cghe->font = UI_GetFontHandle(0, cghe->fontScale);
    }
    if (cghe->font) {
        cghe->fontHeight = (float)UI_TextHeight(cghe->font, cghe->fontScale);
    }

    cghe->hudElemLabel[0] = 0;

    if (elem->label) {
        CG_SafeTranslateHudElemString(elem->label, cghe->hudElemLabel);
    }

    cghe->hudElemText[0] = 0;
    strResult = NULL;

    switch (elem->type) {
    case HE_TYPE_TEXT:

        if (elem->text) {
            CG_SafeTranslateHudElemString(elem->text, cghe->hudElemText);
        }
        break;
    case HE_TYPE_VALUE: {

        double val = (double)elem->value;
        strResult = va("%g", val);
        break;
    }
    case HE_TYPE_PLAYERNAME: {

        int idx = (int)(floorf(elem->value + 0.5f));
        if (idx > 63)
            break;

#if defined(COD2_X64)
        if (idx < 0)
            break;
        I_strncpyz(cghe->hudElemText, cg->bgs.clientinfo[idx].name, 256);
#else
        char *snap = cg_snap();
        I_strncpyz(cghe->hudElemText, (char *)snap + 0xe0920 + idx * 1208, 256);
#endif
        break;
    }
    case HE_TYPE_MAPNAME:
        strResult = CL_GetConfigString(0x14);
        break;
    case HE_TYPE_GAMETYPE:
        strResult = CL_GetConfigString(0x13);
        break;
    case HE_TYPE_MATERIAL:
        break;
    case HE_TYPE_TIMER_DOWN:
    case HE_TYPE_TIMER_UP:
        strResult = CG_FormatTimerString(elem, 0);
        break;
    case HE_TYPE_TENTHS_TIMER_DOWN:
    case HE_TYPE_TENTHS_TIMER_UP:
        strResult = CG_FormatTimerString(elem, 1);
        break;
    case HE_TYPE_CLOCK_DOWN:
    case HE_TYPE_CLOCK_UP:
        strResult = CG_FormatTimerString(elem, 0);
        break;
    default:
        break;
    }

    if (strResult) {
        I_strncpyz(cghe->hudElemText, strResult, 256);
    }

    if (cghe->hudElemLabel[0] && cghe->hudElemText[0]) {

        int outIdx = 0;
        int labelIdx = 0;

        while (outIdx < 255) {
            char ch = cghe->hudElemLabel[labelIdx];
            if (ch == 0)
                break;
            if (ch == '&') {
                if (cghe->hudElemLabel[labelIdx + 1] == '&' && cghe->hudElemLabel[labelIdx + 2] == '1') {
                    labelIdx += 3;
                    break;
                }
            }
            hudElemString[outIdx++] = ch;
            labelIdx++;
        }

        if (outIdx <= 254) {
            int textIdx = 0;
            while (outIdx < 255 && cghe->hudElemText[textIdx]) {
                hudElemString[outIdx++] = cghe->hudElemText[textIdx++];
            }
        }

        if (outIdx <= 254) {
            while (outIdx < 255 && cghe->hudElemLabel[labelIdx]) {
                hudElemString[outIdx++] = cghe->hudElemLabel[labelIdx++];
            }
        }

        if (outIdx > 255)
            outIdx = 255;
        hudElemString[outIdx] = 0;

        memcpy(cghe->hudElemText, hudElemString, 256);

        cghe->textWidth = (float)UI_TextWidth(cghe->hudElemText, 0, cghe->font, cghe->fontScale);
        cghe->hudElemLabel[0] = 0;
        cghe->labelWidth = 0.0f;
    } else if (cghe->hudElemLabel[0] && !cghe->hudElemText[0]) {

        cghe->labelWidth = (float)UI_TextWidth(cghe->hudElemLabel, 0, cghe->font, cghe->fontScale);
    }

    if (cghe->hudElemText[0]) {
        cghe->textWidth = (float)UI_TextWidth(cghe->hudElemText, 0, cghe->font, cghe->fontScale);
    } else {
        cghe->textWidth = 0.0f;
    }

    {
        int typeMask;
        float elemWidth = 0.0f;

        if (elem->type <= 13) {
            typeMask = 1 << elem->type;
        } else {
            typeMask = 0;
        }

        if (typeMask & 0x7be) {

            elemWidth = cghe->labelWidth + cghe->textWidth;
        } else if (typeMask & 0x1840) {

            float w = CG_GetDimValue(elem->width, cghe->fontHeight);
            w = CG_GetWidth(elem, cghe->fontHeight);
            elemWidth = w + cghe->labelWidth;
        } else if (typeMask & 0x2000) {

            elemWidth = 0.0f;
        } else if (typeMask & 0x2040) {

            elemWidth = (float)elem->height;
        } else if (typeMask & 0x1800) {

            float h = CG_GetDimValue(elem->height, cghe->fontHeight);
            float hResult = h;
            int scaleTime = elem->scaleTime;
            if (scaleTime > 0) {
                int serverTime = cg_time();
                int elapsed = serverTime - elem->scaleStartTime;
                if (scaleTime > elapsed) {
                    float toH = CG_GetDimValue(elem->fromHeight, cghe->fontHeight);
                    float lerp = (float)elapsed / (float)scaleTime;
                    lerp = clamp01(lerp);
                    hResult = (h - toH) * lerp + toH;
                }
            }
            elemWidth = hResult;
        } else {
            elemWidth = 0.0f;
        }

        cghe->width = elemWidth;
    }

    {
        int typeMask;
        float elemHeight = 0.0f;

        if (elem->type <= 13) {
            typeMask = 1 << elem->type;
        } else {
            typeMask = 0;
        }

        if (typeMask & 0x7be) {

            elemHeight = cghe->fontHeight;
            if (cghe->fontHeight > elemHeight)
                elemHeight = cghe->fontHeight;
        } else if (typeMask & 0x2040) {

            elemHeight = (float)elem->height;
        } else if (typeMask & 0x1800) {

            float h = CG_GetDimValue(elem->height, cghe->fontHeight);
            float hResult = h;
            int scaleTime = elem->scaleTime;
            if (scaleTime > 0) {
                int serverTime = cg_time();
                int elapsed = serverTime - elem->scaleStartTime;
                if (scaleTime > elapsed) {
                    float toH = CG_GetDimValue(elem->fromHeight, cghe->fontHeight);
                    float lerp = (float)elapsed / (float)scaleTime;
                    lerp = clamp01(lerp);
                    hResult = (h - toH) * lerp + toH;
                }
            }
            elemHeight = hResult;
        } else {
            elemHeight = 0.0f;
        }

        cghe->height = elemHeight;
    }

    cghe->z = elem->z;

    {
        float moveLerp = CG_GetMoveLerpFactor(elem);

        if (moveLerp == 1.0f) {

            float x = elem->x;
            float y = elem->y;
            float width = cghe->width;
            float height = cghe->height;

            x = CG_AlignX(elem->alignOrg, x, width);
            y = CG_AlignY(elem->alignOrg, y, height);

            cghe->x = x;
            cghe->y = y;

            float dummyWidth = 0.0f;
            float dummyHeight = 0.0f;
            int alignScreen = elem->alignScreen;
#if defined(COD2_X64)
            CalcScreenPlacement(&cghe->x, &cghe->y, &dummyWidth, &dummyHeight, (alignScreen >> 3) & 7, alignScreen & 7);
#else
            CalcScreenPlacement(&cghe->x, &cghe->y, &dummyWidth, &dummyHeight, alignScreen & 7, (alignScreen >> 3) & 7);
#endif
        } else {

            float width = cghe->width;
            float height = cghe->height;

            float fromX = elem->fromX;
            float fromY = elem->fromY;
            fromX = CG_AlignX(elem->fromAlignOrg, fromX, width);
            fromY = CG_AlignY(elem->fromAlignOrg, fromY, height);

            float dummyWidth = 0.0f;
            float dummyHeight = 0.0f;
            int fromAlignScreen = elem->fromAlignScreen;
#if defined(COD2_X64)
            CalcScreenPlacement(&fromX, &fromY, &dummyWidth, &dummyHeight, (fromAlignScreen >> 3) & 7, fromAlignScreen & 7);
#else
            CalcScreenPlacement(&fromX, &fromY, &dummyWidth, &dummyHeight, fromAlignScreen & 7, (fromAlignScreen >> 3) & 7);
#endif

            float toX = elem->x;
            float toY = elem->y;
            toX = CG_AlignX(elem->alignOrg, toX, width);
            toY = CG_AlignY(elem->alignOrg, toY, height);

            dummyWidth = 0.0f;
            dummyHeight = 0.0f;
            int alignScreen = elem->alignScreen;
#if defined(COD2_X64)
            CalcScreenPlacement(&toX, &toY, &dummyWidth, &dummyHeight, (alignScreen >> 3) & 7, alignScreen & 7);
#else
            CalcScreenPlacement(&toX, &toY, &dummyWidth, &dummyHeight, alignScreen & 7, (alignScreen >> 3) & 7);
#endif

            cghe->x = fromX + (toX - fromX) * moveLerp;
            cghe->y = fromY + (toY - fromY) * moveLerp;
        }

        cghe->x = (float)(int)(floorf(cghe->x + 0.5f));
        cghe->y = (float)(int)(floorf(cghe->y + 0.5f));
    }

    {
        int serverTime = cg_time();
        int fadeElapsed = serverTime - elem->fadeStartTime;
        int fadeTime = elem->fadeTime;

        if (fadeTime > 0 && fadeTime > fadeElapsed) {

            float lerp;
            if (fadeElapsed <= 0) {
                lerp = 0.0f;
            } else {
                lerp = (float)fadeElapsed / (float)fadeTime;
            }

            byte *fromColor = (byte *)&elem->fromColor;
            byte *toColor = (byte *)&elem->color;

            cghe->color[0] = ((float)(int)toColor[0] + ((float)(int)fromColor[0] - (float)(int)toColor[0]) * lerp) * (1.0f / 255.0f);
            cghe->color[1] = ((float)(int)toColor[1] + ((float)(int)fromColor[1] - (float)(int)toColor[1]) * lerp) * (1.0f / 255.0f);
            cghe->color[2] = ((float)(int)toColor[2] + ((float)(int)fromColor[2] - (float)(int)toColor[2]) * lerp) * (1.0f / 255.0f);
            cghe->color[3] = ((float)(int)toColor[3] + ((float)(int)fromColor[3] - (float)(int)toColor[3]) * lerp) * (1.0f / 255.0f);
        } else {

            byte *color = (byte *)&elem->color;
            cghe->color[0] = (float)(int)color[0] * (1.0f / 255.0f);
            cghe->color[1] = (float)(int)color[1] * (1.0f / 255.0f);
            cghe->color[2] = (float)(int)color[2] * (1.0f / 255.0f);
            cghe->color[3] = (float)(int)color[3] * (1.0f / 255.0f);
        }
    }
}
#endif


void CG_Draw2dHudElems(qboolean foreground)
{
    hudelem_t *elems[64];
    cg_hudelem_t cghe;
    char hudElemString[256];
    hudelem_t *current;
    hudelem_t *archival;
    int elemCount;
    int i;

    byte *ps = (byte *)cg_snap() + 0x0C;
    elemCount = 0;
#if defined(COD2_X64)
    current = (hudelem_t *)(ps + 0x1728);
    archival = (hudelem_t *)(ps + 0x7a8);
#else
    current = (hudelem_t *)(ps + 0x7a8);
    archival = current + 31;
#endif

    for (i = 0; i < 31; i++) {
        if (current[i].type != HE_TYPE_FREE) {
            elems[elemCount++] = &current[i];
        } else {
            break;
        }
    }

    for (i = 0; i < 31; i++) {
        if (archival[i].type != HE_TYPE_FREE) {
            elems[elemCount++] = &archival[i];
        } else {
            break;
        }
    }

#if COD2_APPLE_SDK
#if COD2_APPLE_SDK
    Com_SortLikeWindows(elems, elemCount, sizeof(*elems), (int (*)(const void *, const void *))compare_hudelems);
#else
    qsort(elems, elemCount, sizeof(void *), (int (*)(const void *, const void *))compare_hudelems);
#endif
#else
    qsort(elems, elemCount, sizeof(void *), (int (*)(const void *, const void *))compare_hudelems);
#endif

    if (elemCount <= 0)
        return;

    for (i = 0; i < elemCount; i++) {
        hudelem_t *elem = elems[i];

        if (elem->foreground != foreground)
            continue;

        if (elem->type == HE_TYPE_WAYPOINT)
            continue;

        CG_GetHudElemInfo(elem, &cghe, hudElemString);

        if (cghe.color[3] == 0.0f)
            continue;
        if (CG_DemoBarHides(cghe.y, GetRealHeightFromVirtualHeight(cghe.height)))
            continue;

        if (cghe.hudElemLabel[0]) {
            CG_DrawHudElemString(cghe.hudElemLabel, elem, &cghe);
            cghe.x += cghe.labelWidth;
        }

#if defined(COD2_X64)
        if ((unsigned int)elem->type <= 12) {
#else
        if (elem->type <= 12) {
#endif
            int typeMask = 1 << elem->type;

            if (typeMask & 0x7be) {

                if (cghe.hudElemText[0]) {
                    CG_DrawHudElemString(cghe.hudElemText, elem, &cghe);
                }
            } else if (typeMask & 0x40) {

                char materialName[64];
                if (!CG_ServerMaterialName(elem->materialIndex, materialName, 64))
                    continue;
                void *material = CL_RegisterMaterial(materialName, 7);

                float width = CG_GetWidth(elem, cghe.fontHeight);
                float height = CG_GetHeight(elem, cghe.fontHeight);
                float negHeight = -(cghe.height - height);

                float moveLerp = CG_GetMoveLerpFactor(elem);
                float yPos;
                if (moveLerp == 1.0f) {
                    yPos = cghe.y;
                    yPos = CG_AlignY(elem->alignOrg, yPos, negHeight);
                } else {
                    float fromY = cghe.y;
                    float toY = cghe.y;
                    int fromYAlign = elem->fromAlignOrg & 3;
                    if (fromYAlign == 1)
                        fromY += negHeight * -0.5f;
                    else if (fromYAlign == 2)
                        fromY -= negHeight;
                    int yAlign = elem->alignOrg & 3;
                    if (yAlign == 1)
                        toY += negHeight * -0.5f;
                    else if (yAlign == 2)
                        toY -= negHeight;
#if defined(COD2_X64)
                    yPos = (fromY - toY) * moveLerp + fromY;
#else
                    yPos = (toY - fromY) * moveLerp + fromY;
#endif
                }

                float dummyX = 0.0f;
                float dummyY = 0.0f;
                int alignScreen = elem->alignScreen;
#if defined(COD2_X64)
                CalcScreenPlacement(&dummyX, &dummyY, &width, &height, (alignScreen >> 3) & 7, alignScreen & 7);
#else
                CalcScreenPlacement(&dummyX, &dummyY, &width, &height, alignScreen & 7, (alignScreen >> 3) & 7);
#endif

                CL_DrawStretchPicPhysical(cghe.x, yPos, width, height, 0.0f, 0.0f, 1.0f, 1.0f, cghe.color, (Material *)material);
            } else if (typeMask & 0x1800) {

                char materialName[64];
                if (!CG_ServerMaterialName(elem->materialIndex, materialName, 58))
                    continue;

                void *faceMaterial = CL_RegisterMaterialNoMip(materialName, 7);
#if defined(COD2_X64)
                I_strncat(materialName, 64, "needle");
#else
                I_strncat(materialName, 64, "_hand");
#endif
                void *handMaterial = CL_RegisterMaterialNoMip(materialName, 7);

                float timeVal = 0.0f;
                int serverTime = cg_time();
                int msec;

                switch (elem->type) {
                case HE_TYPE_TIMER_DOWN:
                case HE_TYPE_TENTHS_TIMER_DOWN:
                    msec = elem->time - serverTime + 999;
                    if (msec >= 0)
                        timeVal = (float)msec;
                    break;
#if defined(COD2_X64)
                case HE_TYPE_CLOCK_DOWN:
                    msec = elem->time - serverTime;
#else
                case HE_TYPE_CLOCK_DOWN:
                    msec = elem->time - serverTime + 99;
#endif
                    if (msec >= 0)
                        timeVal = (float)msec;
                    break;
                case HE_TYPE_TIMER_UP:
                case HE_TYPE_TENTHS_TIMER_UP:
                    msec = serverTime - elem->time;
                    if (msec >= 0)
                        timeVal = (float)msec;
                    break;
                case HE_TYPE_CLOCK_UP:
                    msec = serverTime - elem->time;
                    if (msec >= 0)
                        timeVal = (float)msec;
                    break;
                default:
                    break;
                }

                float angle;
                if (elem->duration != 0) {
                    angle = AngleNormalize360(timeVal * 360.0f / (float)elem->duration);
                } else {
                    angle = AngleNormalize360(timeVal * 0.006f);
                }

                float width = CG_GetWidth(elem, cghe.fontHeight);
                float height = CG_GetHeight(elem, cghe.fontHeight);
                float negHeight = -(cghe.height - height);

                float moveLerp2 = CG_GetMoveLerpFactor(elem);
                float yPos2;
                if (moveLerp2 == 1.0f) {
                    yPos2 = cghe.y;
                    yPos2 = CG_AlignY(elem->alignOrg, yPos2, negHeight);
                } else {
                    float fromY = cghe.y;
                    float toY = cghe.y;
                    int fromYAlign = elem->fromAlignOrg & 3;
                    if (fromYAlign == 1)
                        fromY += negHeight * -0.5f;
                    else if (fromYAlign == 2)
                        fromY -= negHeight;
                    int yAlign = elem->alignOrg & 3;
                    if (yAlign == 1)
                        toY += negHeight * -0.5f;
                    else if (yAlign == 2)
                        toY -= negHeight;
#if defined(COD2_X64)
                    yPos2 = (fromY - toY) * moveLerp2 + fromY;
#else
                    yPos2 = (toY - fromY) * moveLerp2 + fromY;
#endif
                }

                float dummyY2 = 0.0f;
                float dummyW = 0.0f;
                int alignScreen2 = elem->alignScreen;
#if defined(COD2_X64)
                CalcScreenPlacement(&dummyY2, &dummyW, &width, &height, (alignScreen2 >> 3) & 7, alignScreen2 & 7);
#else
                CalcScreenPlacement(&dummyY2, &dummyW, &width, &height, alignScreen2 & 7, (alignScreen2 >> 3) & 7);
#endif

                CL_DrawStretchPicPhysical(cghe.x, yPos2, width, height, 0.0f, 0.0f, 1.0f, 1.0f, cghe.color, (Material *)faceMaterial);

                CG_DrawRotatedPicPhysical(cghe.x, yPos2, width, height, angle, cghe.color, (Material *)handMaterial);
            }
        }
    }

    return;
}

void CG_Draw3dHudElems(void)
{
    hudelem_t *elems[64];
    cg_hudelem_t cghe;
    char hudElemString[256];
    hudelem_t *current;
    hudelem_t *archival;
    int elemCount;
    int i;

    if (CG_AreHudElemsHidden())
        return;

    byte *ps = (byte *)cg_snap() + 0x0C;
    elemCount = 0;
#if defined(COD2_X64)
    current = (hudelem_t *)(ps + 0x1728);
    archival = (hudelem_t *)(ps + 0x7a8);
#else
    current = (hudelem_t *)(ps + 0x7a8);
    archival = current + 31;
#endif

    for (i = 0; i < 31; i++) {
        if (current[i].type != HE_TYPE_FREE) {
            elems[elemCount++] = &current[i];
        } else {
            break;
        }
    }

    for (i = 0; i < 31; i++) {
        if (archival[i].type != HE_TYPE_FREE) {
            elems[elemCount++] = &archival[i];
        } else {
            break;
        }
    }

#if COD2_APPLE_SDK
#if COD2_APPLE_SDK
    Com_SortLikeWindows(elems, elemCount, sizeof(*elems), (int (*)(const void *, const void *))compare_hudelems);
#else
    qsort(elems, elemCount, sizeof(void *), (int (*)(const void *, const void *))compare_hudelems);
#endif
#else
    qsort(elems, elemCount, sizeof(void *), (int (*)(const void *, const void *))compare_hudelems);
#endif

    if (elemCount <= 0)
        return;

    for (i = 0; i < elemCount; i++) {
        hudelem_t *elem = elems[i];

        if (elem->type != HE_TYPE_WAYPOINT)
            continue;

        CG_GetHudElemInfo(elem, &cghe, hudElemString);

        if (cghe.hudElemLabel[0]) {
            CG_DrawHudElemString(cghe.hudElemLabel, elem, &cghe);
            cghe.x += cghe.labelWidth;
        }

        if (elem->type != HE_TYPE_WAYPOINT)
            continue;

        byte *colorBytes = (byte *)&elem->color;
        if (colorBytes[3] == 0)
            continue;

        char materialName[64];
        if (!CG_ServerMaterialName(elem->materialIndex, materialName, 64))
            continue;

        void *material = CL_RegisterMaterial(materialName, 7);

        float height = CG_GetHeight(elem, cghe.fontHeight);

        if (height == 0.0f)
            continue;

        vec3_t pos;
        pos[0] = elem->x;
        pos[1] = elem->y;
        pos[2] = elem->z;

        float alpha = (float)(int)colorBytes[3] / 255.0f;

        int renderFxFlags = 0;
        if (elem->value > 0.0f) {
            height *= 0.0043f;
            renderFxFlags = 0x3000;
        }

        byte rgbaColor[4];
        rgbaColor[0] = 0xFF;
        rgbaColor[1] = 0xFF;
        rgbaColor[2] = 0xFF;
#if COD2_APPLE_SDK
        rgbaColor[3] = (byte)(int)(__builtin_rintf(alpha * 255.0f));
#else
        rgbaColor[3] = (byte)(int)(floorf(alpha * 255.0f + 0.5f));
#endif

        CL_DrawSprite((Material *)material, rgbaColor, pos, height, 0.0f, renderFxFlags);
    }

    return;
}

const unsigned char __ZZ25CG_DrawRotatedPicPhysicalfffffPKfP8MaterialE4sign[480] = {
    0x00, 0x00, 0x80, 0xbf, 0x00, 0x00, 0x80, 0xbf, 0x00, 0x00, 0x80, 0x3f, 0x00, 0x00, 0x80, 0xbf,
    0x00, 0x00, 0x80, 0x3f, 0x00, 0x00, 0x80, 0x3f, 0x00, 0x00, 0x80, 0xbf, 0x00, 0x00, 0x80, 0x3f,
    0x07, 0x0f, 0x1a, 0x00, 0x07, 0x0f, 0x1a, 0x00, 0x07, 0x0f, 0x1a, 0x00, 0x40, 0x0e, 0x1a, 0x00,
    0x40, 0x0e, 0x1a, 0x00, 0x40, 0x0e, 0x1a, 0x00, 0x91, 0x0e, 0x1a, 0x00, 0x40, 0x0e, 0x1a, 0x00,
    0xde, 0x0f, 0x1a, 0x00, 0x40, 0x0e, 0x1a, 0x00, 0xbc, 0x0f, 0x1a, 0x00, 0x9a, 0x0f, 0x1a, 0x00,
    0x78, 0x0f, 0x1a, 0x00, 0x56, 0x0f, 0x1a, 0x00, 0x34, 0x0f, 0x1a, 0x00, 0x40, 0x0e, 0x1a, 0x00,
    0x40, 0x0e, 0x1a, 0x00, 0x07, 0x0f, 0x1a, 0x00, 0x40, 0x0e, 0x1a, 0x00, 0x40, 0x0e, 0x1a, 0x00,
    0x40, 0x0e, 0x1a, 0x00, 0x40, 0x0e, 0x1a, 0x00, 0x40, 0x0e, 0x1a, 0x00, 0x40, 0x0e, 0x1a, 0x00,
    0x40, 0x0e, 0x1a, 0x00, 0x40, 0x0e, 0x1a, 0x00, 0x40, 0x0e, 0x1a, 0x00, 0x40, 0x0e, 0x1a, 0x00,
    0x40, 0x0e, 0x1a, 0x00, 0x40, 0x0e, 0x1a, 0x00, 0x40, 0x0e, 0x1a, 0x00, 0x40, 0x0e, 0x1a, 0x00,
    0x40, 0x0e, 0x1a, 0x00, 0x40, 0x0e, 0x1a, 0x00, 0x40, 0x0e, 0x1a, 0x00, 0x40, 0x0e, 0x1a, 0x00,
    0x40, 0x0e, 0x1a, 0x00, 0x40, 0x0e, 0x1a, 0x00, 0x40, 0x0e, 0x1a, 0x00, 0x9b, 0x0e, 0x1a, 0x00,
    0x00, 0x00, 0x00, 0x80, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x80, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x80, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x80, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x80, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x80, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x80, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x80, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0xff, 0xff, 0xff, 0x7f, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x80, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0xff, 0xff, 0xff, 0x7f, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x80, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x80, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x80, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x80, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00
};
