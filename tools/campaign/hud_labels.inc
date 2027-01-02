static float VehicleSight(const SpPose *pose, unsigned hull, const float *from,
                          const float *to, const float *axis)
{
    extern clipMap_t cm;
    extern int CM_TransformedBoxTrace(trace_t *,const float *,const float *,const float *,
                                      const float *,clipHandle_t,int,const float *,const float *);
    if (hull && hull < (unsigned)cm.numSubModels) {
        const float point[3] = {0};
        trace_t hit = {.fraction = 1};
        CM_TransformedBoxTrace(&hit,from,to,point,point,hull,-1,pose->origin,pose->angles);
        return hit.startsolid ? 1 : hit.fraction;
    }
    /* Some vehicles have no inline brush. Retain the script's short
       center test for that case, using the physical chassis height. */
    float along = 0, distance = 0;
    for (int j = 0; j < 3; ++j) {
        float d = pose->origin[j]+(j == 2 ? 45 : 0)-from[j];
        along += d*axis[j];
        distance += d*d;
    }
    return along > 0 && distance-along*along <= 40*40 ? along/1200 : 1;
}

static int LookAt(SpWorld *w, const SpFrame *f)
{
    const float *from = cg->refdef.vieworg, *axis = cg->refdef.viewaxis[0];
    const SpEntity *player = w->host->entities;
    float to[3];
    for (int i = 0; i < 3; ++i) to[i] = from[i]+axis[i]*1200;
    float best = SpLine(w,from,to,player->pose.id).fraction;
    SpRayHit person = {.fraction = best};
    SpTraceSoldiers(&person,from,to,player->pose.id);
    SpId id = person.surface;
    if (id.generation) best = person.fraction;
    const char *name = NULL, *role = NULL;
    if (id.generation && best*1200 <= 512)
        name = SpSoldierIdentity(id,&role);
    int vehicle = 0;
    char title[160];
    for (unsigned i = 0; i < f->count; ++i) {
        SpId candidate = f->poses[i].id;
        if (!candidate.slot || candidate.generation == player->parent.generation ||
            candidate.generation == w->vehicle.generation) continue;
        SpVehicleLabel item;
        if (!SpVehicleIdentity(w,candidate,&item)) continue;
        float fraction = VehicleSight(&item.body,item.hull,from,to,axis);
        if (fraction >= best) continue;
        best = fraction;
        id = candidate;
        vehicle = 1;
        snprintf(title,sizeof(title),"%s",item.name);
        name = title;
        role = item.role;
    }
    if (!name || !*name) return 0;
    float x = roundf(cls.vidConfig.width*.5f+25*sy), y = cls.vidConfig.height*.5f-2*sy;
    float width = cls.vidConfig.width-x-5*sy;
    const char *first = Local(name), *second = Local(role);
    GameText(first,x,y,16*sy,width,"",(float[]){0,1,0,1},0);
    GameText(second,x,y+20*sy,16*sy,width,"",(float[]){1,1,1,.72f},0);
    if (getenv("COD2_CAMPAIGN_TRACE") && !(f->state.tick%20))
        fprintf(stderr,"Label %u %s %u seat %d at %.1f %.1f named %d role %d\n",
                f->state.tick,vehicle ? "vehicle" : "soldier",id.slot,
                !!player->parent.generation,x,y,strcmp(name,first) != 0,role && strcmp(role,second) != 0);
    return !vehicle;
}
