#include "common_types.h"
#include <assert.h>

extern qboolean Scr_SetObjectField(unsigned int, int, int);
gentity_t g_entities[1024];
void * const imp_g_entities = g_entities;
static vec3_t value = {1069, 2761, 87};
static int links;

void Scr_GetVector(unsigned int index, float *out) { assert(!index); memcpy(out, value, sizeof(value)); }
int Scr_GetInt(unsigned int index) { assert(0); return 0; }
float Scr_GetFloat(unsigned int index) { return 0; }
unsigned int Scr_GetConstStringIncludeNull(unsigned int index) { return 0; }
void Scr_SetString(scr_string_t *out, unsigned int id) { *out = id; }
scr_entref_t Scr_GetEntityRef(unsigned int index) { scr_entref_t ref = {0}; return ref; }
void Scr_Error(const char *message) { abort(); }
void Scr_ParamError(unsigned int index, const char *message) { assert(0); }
void Scr_SetHudElemField(int entnum, int offset) { assert(0); }
void Scr_SetClientField(gclient_t *c, int offset) { assert(0); }
void SV_LinkEntity(gentity_t *ent) { assert(ent == &g_entities[617]); ++links; }
int main(void)
{
    gentity_t *ent = &g_entities[617];
    ent->r.linked = 1;
    ent->s.pos.trTime = 91;
    ent->s.pos.trDelta[0] = 12;
    assert(Scr_SetObjectField(0, 617, 1));
    assert(!memcmp(ent->r.currentOrigin, value, sizeof(value)));
    assert(!memcmp(ent->s.pos.trBase, value, sizeof(value)));
    assert(!ent->s.pos.trTime && !ent->s.pos.trDelta[0] && links == 1);
    ent->r.linked = 0;
    assert(Scr_SetObjectField(0, 617, 1) && links == 1);
    assert(Scr_SetObjectField(0, 617, 9));
    assert(!memcmp(ent->r.currentAngles, value, sizeof(value)));
    assert(!memcmp(ent->s.apos.trBase, value, sizeof(value)));
    puts("PASS scripted entity transforms and collision relink");
    return 0;
}
