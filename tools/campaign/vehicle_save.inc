/* Canonical state is checked after replay. No VM pointers, graphics
   resources or sound channels enter the checkpoint. */
#include "save_state.h"

static const SpField weaponFields[] = {
    SP_FIELD(GunDef,name,"string64"), SP_FIELD(GunDef,sound,"string64"),
    SP_FIELD(GunDef,flash,"string64"), SP_FIELD(GunDef,left,"f32"),
    SP_FIELD(GunDef,right,"f32"), SP_FIELD(GunDef,up,"f32"),
    SP_FIELD(GunDef,down,"f32"), SP_FIELD(GunDef,rate,"f32"),
    SP_FIELD(GunDef,range,"f32"), SP_FIELD(GunDef,cooldown,"u32"),
    SP_FIELD(GunDef,damage,"i32"), SP_FIELD(GunDef,playerDamage,"i32"), {0}
};

static const SpField driveFields[] = {
    SP_FIELD(Fleet,input.forward,"i32"), SP_FIELD(Fleet,input.right,"i32"),
    SP_FIELD(Fleet,input.attack,"bool"), SP_FIELD(Fleet,input.use,"bool"),
    SP_FIELD(Fleet,input.previous,"bool"), SP_FIELD(Fleet,input.active,"bool"),
    SP_FIELD(Fleet,input.pitch,"f32"), SP_FIELD(Fleet,input.yaw,"f32"), {0}
};

void SpCaptureVehicles(SpBuffer *out)
{
    const Fleet *f = &fleet;
    const SpHost *h = f->world->host;
    if (f->count > h->capacity || f->riderCount > h->capacity ||
        f->gunCount > h->capacity || f->pending > SP_COMMANDS) {
        out->failed = 1;
        return;
    }
    SpFields(out,f,driveFields,NULL);
    SpNumber(out,f->pending);
    for (unsigned i = 0; i < f->pending; ++i)
        SpFields(out,f->deferred+i,spCommandFields,NULL);

    /* Rebuild immutable node geometry, model tags and vehicle definitions
       from the verified local input. Capture the order of dynamic slots
       since it determines which notifications the VM observes first. */
    SpNumber(out,f->count);
    for (unsigned i = 0; i < f->count; ++i) {
        const Vehicle *v = f->bySlot[f->slots[i]];
        SpFields(out,v,vehicleFields,NULL);
        if (v->wakeHeight) SpWords(out,&v->routeHeight,1);
        SpString(out,v->def->name);
    }
    SpNumber(out,f->riderCount);
    for (unsigned i = 0; i < f->riderCount; ++i) {
        unsigned slot = f->riderSlots[i];
        SpNumber(out,slot);
        const Rider *r = f->riders[slot];
        SpFields(out,r,riderFields,NULL);
        if (!slot && r->id.generation && r->turnFraction != 1) SpWords(out,&r->turnFraction,1);
    }
    SpNumber(out,f->gunCount);
    for (unsigned i = 0; i < f->gunCount; ++i) {
        const Gun *g = f->guns[f->gunSlots[i]];
        SpFields(out,g,gunFields,NULL);
        SpFields(out,&g->def,weaponFields,NULL);
    }
}
