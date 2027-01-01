/* The installed menu list supplies the rectangles, colours, shaders and
   draw order. Only owner draws are read. No archive actions are run. */
#include "hud.h"
#include "PC/cgame_mp/cg_local.h"

extern void SetScreenScaling(float,float,int,int,int,int);
extern void CalcScreenPlacement(float *,float *,float *,float *,int,int);
extern void CG_DrawRotatedPicPhysical(float,float,float,float,float,const float *,MaterialHandle);
extern void CG_UpdateCompassOrientation(void);

static void MenuReader(void)
{
    extern void String_Init(void), Menu_Setup(displayContextDef_t *);
    static displayContextDef_t dc;
    static int initialized;
    if (!initialized) {
        String_Init();
        Menu_Setup(&dc);
        initialized = 1;
    }
}

static struct {
    HudClock clock;
    HudGear gear;
    unsigned tick, stanceTime;
    int stance, initialized, count;
    float last[3];
    const itemDef_t *items[128];
} hud;

static void ReadHud(void)
{
    extern MenuList *UI_LoadMenus(const char *,int);
    MenuReader();
    SetScreenScaling(1,1,0,0,cls.vidConfig.width,cls.vidConfig.height);
    MenuList *list = UI_LoadMenus("ui/hud.txt",3);
    /* Loading a training prompt later reuses the list storage. */
    for (int i = 0; list && i < list->menuCount; ++i) {
        const menuDef_t *menu = list->menus[i];
        if (!(menu->window.dynamicFlags[0] & 4)) continue;
        for (int j = 0; j < menu->itemCount; ++j) {
            const itemDef_t *item = menu->items[j];
            if (item->window.ownerDraw && (item->window.dynamicFlags[0] & 4) &&
                hud.count < (int)(sizeof(hud.items)/sizeof(hud.items[0])))
                hud.items[hud.count++] = item;
        }
    }
    hud.initialized = 1;
}

void SpOverlayTick(const SpMission *m, const SpClock *s, int list)
{
    const SpPresentation *ui = &m->display;
    int show = list || m->inventory.frozen;
    for (int i = 0; i < SP_HUD && !show; ++i) {
        const SpHud *e = ui->hud+i;
        show = e->used && e->foreground && e->alpha > 0 && !strcasecmp(e->shader,"black");
    }
    const float *p = s->player.feet;
    if (hypotf(p[0]-hud.last[0],p[1]-hud.last[1]) >= 16) {
        memcpy(hud.last,p,sizeof(hud.last));
        show = 1;
    }
    if (hud.stance != m->world->playerStance) {
        hud.stance = m->world->playerStance;
        hud.stanceTime = s->tick;
    }
    HudCompassTick(&hud.clock,ui,s->tick,show);
    HudGearTick(&hud.gear,&m->inventory,s->tick,list);
    hud.tick = s->tick;
}

static rectDef_t HudRect(const itemDef_t *item)
{
    rectDef_t r = item->window.rect[0];
    CalcScreenPlacement(&r.x,&r.y,&r.w,&r.h,r.horzAlign,r.vertAlign);
    return r;
}

static void HudPicture(const itemDef_t *item, rectDef_t r, MaterialHandle mat, float angle, float alpha)
{
    if (!mat || !(alpha > 0)) return;
    float color[4];
    memcpy(color,item->window.foreColor,sizeof(color));
    color[3] *= alpha;
    if (angle) CG_DrawRotatedPicPhysical(r.x,r.y,r.w,r.h,angle,color,mat);
    else re.DrawStretchPic(r.x,r.y,r.w,r.h,0,0,1,1,color,mat);
    if (!(hud.tick%20) && getenv("COD2_CAMPAIGN_TRACE"))
        fprintf(stderr,"HUD %u layer %d x %.1f y %.1f w %.1f h %.1f alpha %.2f material %s\n",
                hud.tick,item->window.ownerDraw,r.x,r.y,r.w,r.h,color[3],mat->info.name);
}

static void CompassIcon(const itemDef_t *item, const float *p, float size,
                        float angle, MaterialHandle mat, float alpha, float range)
{
    rectDef_t r = HudRect(item);
    float x,y;
    HudProject(cg->refdef.vieworg,cg->refdefViewAngles[1],p,range,&x,&y);
    float scale = r.w/160;
    r.x += r.w*.5f+(x-size*.5f)*scale;
    r.y += r.h*.5f+(y-size*.5f)*scale;
    r.w = r.h = size*scale;
    HudPicture(item,r,mat,angle,alpha);
}

static void CompassGoals(const itemDef_t *item, const SpPresentation *ui,
                         const SpFrame *f, float alpha, float range)
{
    for (int i = 0; i < SP_OBJECTIVES; ++i) {
        const SpObjective *o = ui->objectives+i;
        if (!(hud.clock.selected & (1u<<i)) || !strcmp(o->state,"done")) continue;
        const float *main = o->positioned && !(o->markers & 1) ? o->location : NULL;
        if (o->entity.generation) {
            main = NULL;
            for (unsigned j = 0; j < f->count; ++j)
                if (f->poses[j].id.generation == o->entity.generation &&
                    f->poses[j].id.slot == o->entity.slot) main = f->poses[j].origin;
        }
        MaterialHandle icon = CL_RegisterMaterial(*o->icon ? o->icon : "objective",7);
        for (int n = -1; n < 32; ++n) {
            if (n >= 0 && !(o->markers & (1u<<n))) continue;
            const float *p = n < 0 ? main : o->points[n];
            if (!p) continue;
            CompassIcon(item,p,16,0,icon,alpha,range);
            /* The VM stores the first pulse's end. Keep the remaining
               nine pulses entirely on the display side. */
            if (o->ringUntil && hud.tick < o->ringUntil+9000/SP_TICK_MS) {
                unsigned elapsed = (hud.tick+1000/SP_TICK_MS-o->ringUntil)*SP_TICK_MS;
                float phase = (elapsed%1000)*.001f;
                CompassIcon(item,p,phase*(elapsed < 1000 ? 64 : 32),0,
                            CL_RegisterMaterial("objective_ring",7),
                            fminf(alpha,1-fabsf(2*phase-1)),range);
            }
        }
    }
}

static void CompassActors(const itemDef_t *item, const SpMission *m,
                          const SpFrame *f, float alpha, float range)
{
    int vehicle = item->window.ownerDraw == 88;
    for (unsigned i = 0; i < f->count; ++i) {
        const SpPose *pose = f->poses+i;
        if (!pose->id.slot) continue;
        if (vehicle) {
            SpVehicleView v;
            if (pose->id.generation == m->world->vehicle.generation ||
                !SpVehicleViewFor(m->world,pose->id,&v) || !v.compass) continue;
        } else if (!m->actors[pose->id.slot] || !SpCompassAlly(pose->id)) continue;
        if (hypotf(pose->origin[0]-cg->refdef.vieworg[0],pose->origin[1]-cg->refdef.vieworg[1]) > range)
            continue;
        CompassIcon(item,pose->origin,vehicle ? 16 : 10,
                    cg->refdefViewAngles[1]-pose->angles[1],item->window.background,alpha,range);
    }
}

static void HudText(const itemDef_t *item, const char *text, float x, float y,
                    float width, int right, float alpha)
{
    if (!text || !*text || alpha <= 0 || !font || width <= 0) return;
    float scale = 48*item->textscale*sy/font->pixelHeight;
    float w = re.TextWidth(text,4096,font)*scale;
    if (w > width) {
        scale *= width/w;
        w = width;
    }
    float color[4];
    memcpy(color,item->window.foreColor,sizeof(color));
    color[3] *= alpha;
    re.DrawText(text,4096,font,roundf(x+(right ? width-w : 0)),roundf(y),
                scale,scale,color,item->textStyle);
}

static void HudObjectives(const itemDef_t *item, rectDef_t r, const SpPresentation *ui)
{
    if (item->window.ownerDraw == 96) {
        HudText(item,Local("CGAME_MISSIONOBJECTIVES"),r.x,r.y+48*item->textscale*sy,r.w,0,1);
        return;
    }
    for (int i = 0; i < SP_OBJECTIVES; ++i) {
        const SpObjective *o = ui->objectives+i;
        if (!*o->state || !strcmp(o->state,"invisible") || !strcmp(o->state,"empty")) continue;
        const char *title = Local(o->text), *slot = strstr(title,"&&1");
        char line[1024];
        if (slot && *o->argument) {
            snprintf(line,sizeof(line),"%.*s%s%s",(int)(slot-title),title,o->argument,slot+3);
            title = line;
        }
        if (!*title) continue;
        const char *box = !strcmp(o->state,"done") ? "checkbox_done" :
                          hud.clock.selected & (1u<<i) ? "checkbox_current" : "checkbox_active";
        HudPicture(item,r,CL_RegisterMaterial(box,7),0,1);
        float x = r.x+r.w+4*sy;
        HudText(item,title,x,r.y+48*item->textscale*sy,cls.vidConfig.width-x-16*sy,0,1);
        r.y += r.h+4*sy;
    }
}

#include "hud_weapons.inc"

static void DrawHud(const SpMission *m, const SpFrame *f, int list)
{
    if (!hud.initialized) ReadHud();
    SpWorld *world = m->world;
    float alpha = HudFade(hud.clock.compass,hud.tick,8000), range = SpCompassRange();
    const char *north = world->host->count > 1 ? SpRead(world->records+1,"northyaw") : NULL;
    cg->compassNorthYaw = north ? strtof(north,NULL) : 0;
    /* SpArmsDraw installed the final camera, including vehicle and scripted views. */
    const float *axis = cg->refdef.viewaxis[0];
    cg->refdefViewAngles[1] = atan2f(axis[1],axis[0])*57.2957795f;
    CG_UpdateCompassOrientation();
    int mounted = SpPlayerAtGun(world);
    HudAim(m,mounted);
    for (int i = 0; i < hud.count; ++i) {
        const itemDef_t *item = hud.items[i];
        rectDef_t r = HudRect(item);
        MaterialHandle mat = item->window.background;
        switch (item->window.ownerDraw) {
        case 5: case 6: case 81:
        case 100: case 101: case 102: case 103: case 104: case 105:
            if (!mounted) HudEquipment(item,r,m);
            break;
        case 96: case 97: if (list) HudObjectives(item,r,&m->display); break;
        case 84: HudPicture(item,r,mat,cg->compassYaw,alpha); break;
        case 85: HudPicture(item,r,mat,0,alpha); break;
        case 86: if (alpha) CompassGoals(item,&m->display,f,alpha,range); break;
        case 87: case 88: if (alpha) CompassActors(item,m,f,alpha,range); break;
        case 20:
            if (!world->vehicle.generation && !SpPlayerAtGun(world)) {
                const char *name = hud.stance == 1 ? "stance_prone" :
                                   hud.stance == 2 ? "stance_crouch" : "stance_stand";
                HudPicture(item,r,CL_RegisterMaterial(name,7),0,
                           hud.stance ? 1 : HudFade(hud.stanceTime,hud.tick,1700));
            }
            break;
        case 90: case 91: {
            SpVehicleView v;
            if (!world->vehicle.generation ||
                world->host->entities[0].parent.generation != world->vehicle.generation ||
                world->host->entities[0].parent.slot != world->vehicle.slot ||
                !SpPlayerAtGun(world) || !SpVehicleViewFor(world,world->vehicle,&v)) break;
            int barrel = item->window.ownerDraw == 91;
            if (barrel) {
                /* The barrel item is anchored to the tank center. Its
                   pivot sits three quarters of the way down the image. */
                float yaw = v.turret*.01745329252f;
                r.x -= r.w*(.5f+.25f*sinf(yaw));
                r.y -= r.h*(.5f+.25f*cosf(yaw));
            }
            HudPicture(item,r,mat,barrel ? -v.turret : 0,1);
            break;
        }
        }
    }
}
