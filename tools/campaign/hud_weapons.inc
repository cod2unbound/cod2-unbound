/* A turret is not a weapon in the player's inventory. Look up its
   reticle without putting the turret in a player slot or registering an
   additional simulation weapon. Cache each file for the whole mission. */
static const WeaponDef *HudMountedWeapon(SpWorld *world)
{
    extern WeaponDef *BG_LoadWeaponDefInternal(const char *,const char *);
    static struct { char name[48]; const WeaponDef *def; } guns[256];
    static unsigned count;
    const char *name = SpMountedWeapon(world);
    if (!name || !*name || strlen(name) >= sizeof(guns[0].name) ||
        name[strspn(name,"abcdefghijklmnopqrstuvwxyz0123456789_-")]) return NULL;
    for (unsigned i = 0; i < count; ++i)
        if (!strcmp(guns[i].name,name)) return guns[i].def;
    if (count == sizeof(guns)/sizeof(guns[0])) return NULL;
    strcpy(guns[count].name,name);
    guns[count].def = BG_LoadWeaponDefInternal("sp",name);
    return guns[count++].def;
}

static void HudAim(const SpMission *m, int mounted, int friendly)
{
    const SpInventory *inv = &m->inventory;
    const playerState_t *ps = &cg->predictedPlayerState;
    if (!mounted && (!inv->current || inv->disabled || SpUsingBinoculars(inv->weaponState) ||
        ps->fWeaponPosFrac >= 1 || ps->weaponstate == 1 || ps->weaponstate == 2 ||
        ps->weaponstate == 5 || ps->weaponstate == 10 || ps->weaponstate == 11)) return;
    const WeaponDef *def = mounted ? HudMountedWeapon(m->world) : m->definition(inv->current);
    if (!def) return;
    float x = cls.vidConfig.width*.5f, y = cls.vidConfig.height*.5f;
    float scale = sy;
    if (!mounted && ps->fWeaponPosFrac > 0) {
        float fade = cg->playerEntity.bPositionToADS ? def->fAdsCrosshairInFrac : def->fAdsCrosshairOutFrac;
        if (fade > 0) scale *= .5f+.5f*fminf(1,(1-ps->fWeaponPosFrac)/fade);
    }
    const char *center = def->szReticleCenter, *side = def->szReticleSide;
    int trace = !(hud.tick%20) && getenv("COD2_CAMPAIGN_TRACE");
    if (center && *center && def->iReticleCenterSize > 0) {
        float w = def->iReticleCenterSize*scale;
        re.DrawStretchPic(x-w*.5f,y-w*.5f,w,w,0,0,1,1,light,SpHudMaterial(center,7));
        if (trace) fprintf(stderr,"AimHUD %u center %s size %.2f\n",hud.tick,center,w);
    }
    if (!side || !*side || def->iReticleSideSize <= 0) return;
    extern void BG_GetSpreadForWeapon(const playerState_t *,int,float *,float *);
    float minimum = 0, maximum = 0;
    if (!mounted && ps->weapon) BG_GetSpreadForWeapon(ps,ps->weapon,&minimum,&maximum);
    float fraction = mounted ? 0 : ps->aimSpreadScale/255.f;
    float spread = (minimum+(maximum-minimum)*fraction)*(scale/sy);
    float fov = tanf(cg->refdef.fov_y*.00872664626f);
    float gap = fov > 0 ? 240*tanf(spread*.01745329252f)/fov : 0;
    float size = def->iReticleSideSize*scale;
    float radius = fmaxf(def->iReticleMinOfs,gap)*sy + size*(.5f-def->fHipReticleSidePos);
    const float color[4] = {friendly ? .25f : 1,1,friendly ? .25f : 1,1-fraction};
    const int dx[] = {0,1,0,-1}, dy[] = {-1,0,1,0};
    MaterialHandle material = SpHudMaterial(side,7);
    /* Match CG_DrawCrosshair's eighth-tile correction when the same
       asymmetric image is rotated for the other three arms. */
    for (int i = 0; i < 4; ++i) {
        float left = x+dx[i]*radius-size*.5f-(i >= 2 ? size*.125f : 0);
        float top = y+dy[i]*radius-size*.5f-(!i || i == 3 ? size*.125f : 0);
        CG_DrawRotatedPicPhysical(left,top,size,size,90.f*i,color,material);
    }
    if (trace) fprintf(stderr,"AimHUD %u side %s size %.2f radius %.2f\n",hud.tick,side,size,radius);
}

static void HudEquipment(const itemDef_t *item, rectDef_t r, const SpMission *m)
{
    const SpInventory *inv = &m->inventory;
    const HudGear *g = &hud.gear;
    int layer = item->window.ownerDraw;
    int offhand = layer >= 100;
    float alpha = HudFade(offhand ? g->grenades : g->ammo,hud.tick,3000);
    if (!alpha || inv->disabled || SpUsingBinoculars(inv->weaponState)) return;
    int smoke = layer & 1;
    int index = offhand ? g->index[smoke] : g->weapon;
    if (!index) return;
    const WeaponDef *def = m->definition(index);
    if (!def) return;
    char text[32];
    switch (layer) {
    case 6:
        HudPicture(item,r,item->window.background,0,alpha);
        if (!(hud.tick%20) && getenv("COD2_CAMPAIGN_TRACE"))
            fprintf(stderr,"AmmoHUD %u %s %d %d frag %d smoke %d\n",hud.tick,
                    inv->items[index].name,g->clip,g->reserve,g->count[0],g->count[1]);
        break;
    case 81:
        HudText(item,Local(def->szDisplayName),r.x,r.y,r.w-28*sy,1,alpha);
        break;
    case 5:
        snprintf(text,sizeof(text),"%2d",g->clip);
        HudText(item,text,r.x,r.y,r.w*.4f,0,alpha);
        if (!def->bClipOnly) {
            HudText(item,"|",r.x+r.w*.38f,r.y,r.w*.15f,0,alpha);
            snprintf(text,sizeof(text),"%d",g->reserve);
            HudText(item,text,r.x+r.w*.5f,r.y,r.w*.5f,1,alpha);
        }
        break;
    case 100: case 101: {
        const char *name = def->szHudIcon;
        HudPicture(item,r,name && *name ? SpHudMaterial(name,7) : item->window.background,0,alpha);
        break;
    }
    case 102: case 103:
        snprintf(text,sizeof(text),"%d",g->count[smoke]);
        HudText(item,text,r.x,r.y,r.w,0,alpha);
        break;
    case 104: case 105:
        HudText(item,Local(smoke ? "WEAPON_SMOKEGRENADE" : "WEAPON_FRAGGRENADE"),
                r.x,r.y,cls.vidConfig.width-r.x-2*sy,0,alpha);
        break;
    }
}
