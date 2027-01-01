#include "win32/win_cod2x_benchmark147.h"
extern const FramePlan147 *Cod2x_TuneResults(int *, int *, int *, FrameSetup147 *);

void UI_Cod2xTuneMenu(int buttons)
{
    const char *name = "cod2x_fpstune";
    if (Dvar_GetInt("ui_fpstune") != buttons)
        Dvar_SetIntByName("ui_fpstune",buttons);
    if (!uiInfo || !Menus_FindByName(&uiInfo->uiDC,name)) return;
    menuDef_t *focused = Menu_GetFocused(&uiInfo->uiDC);
    int current = focused && focused->window.name && !strcmp(focused->window.name,name);
    if (!buttons) {
        Menus_CloseByName(&uiInfo->uiDC,name);
        if (current && !Menu_GetFocused(&uiInfo->uiDC))
            Key_SetCatcher(Key_GetCatcher() & ~8);
    } else if (!current && Menus_OpenByName(&uiInfo->uiDC,name)) {
        Key_SetCatcher(Key_GetCatcher() | 8);
    }
}

static void UI_Cod2xTuneDraw(void)
{
    int pass, pos, best;
    FrameSetup147 chosen;
    const FramePlan147 *p = Cod2x_TuneResults(&pass,&pos,&best,&chosen);
    if (!p) return;
    static const float bg[] = {.06f,.065f,.06f,.86f}, ink[] = {1,1,1,1}, accent[] = {.85f,.95f,.6f,1};
    static const char *wait[] = {"Original","Precise","Hybrid"};
    static const char *core[] = {"All","Fast","Single","Both"};
    static const char *priority[] = {"Start","Above","High"};
    char buf[192];
    FontHandle font = UI_GetFontHandle(0,.22f);
    UI_FillRect(18,34,604,358,0,0,bg);
    if (pass < 0) strcpy(buf,"Preparing the map");
    else if (pass == 3)
        snprintf(buf,sizeof(buf),"Test complete     %s     %s     %s     Timer %s  %.2f ms",
                 wait[chosen.sleep],priority[chosen.priority],core[chosen.cpu],chosen.timer ? "on" : "off",chosen.resolution);
    else if (pass == 2) snprintf(buf,sizeof(buf),"Testing timer interval %d of %d     %.2f ms",pos+1,p->intervalsCount,p->intervals[pos]);
    else snprintf(buf,sizeof(buf),"Testing setting %d of %d     %s",pos+1,p->count,pass ? "With limit" : "Without limit");
    UI_DrawText(buf,192,font,31,58,0,0,.26f,accent,0);
    UI_DrawText("Top number: uncapped average. Bottom number: variation at the limit. Lower variation is steadier.",
                192,font,31,79,0,0,.20f,ink,0);
    int cols = p->count/6;
    float width = 498.f/cols;
    for (int i = 0; i < p->count; ++i) {
        FrameSetup147 c = p->choices[i];
        float x = 119 + i%cols*width, y = 131 + i/cols*37;
        const float *color = i == best || (pass >= 0 && pass < 2 && i == pos) ? accent : ink;
        if (i < cols) {
            UI_DrawText(priority[c.priority],16,font,x,98,0,0,.17f,ink,0);
            UI_DrawText(core[c.cpu],16,font,x,110,0,0,.17f,ink,0);
        }
        if (!(i%cols)) {
            snprintf(buf,sizeof(buf),"%s / %s",wait[c.sleep],c.timer ? "on" : "off");
            UI_DrawText(buf,32,font,31,y,0,0,.19f,ink,0);
        }
        if (p->free[i].rate) {
            snprintf(buf,sizeof(buf),"%.0f",p->free[i].rate);
            UI_DrawText(buf,16,font,x,y,0,0,.19f,color,0);
        }
        if (p->capped[i].rate) {
            snprintf(buf,sizeof(buf),"%.1f",p->capped[i].variation);
            UI_DrawText(buf,16,font,x,y+13,0,0,.18f,color,0);
        }
    }
    for (int i = 0; i < p->intervalsCount; ++i) {
        if (!p->sweep[i].rate) continue;
        snprintf(buf,sizeof(buf),"%.2f ms   %.1f",p->intervals[i],p->sweep[i].variation);
        UI_DrawText(buf,32,font,31+i%6*97,346+i/6*16,0,0,.18f,ink,0);
    }
}
