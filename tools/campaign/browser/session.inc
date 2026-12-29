/* One in-memory world per page instance. These calls share movement,
   contact, training responses and the VM tick with checkpoint replay. */
#include <emscripten.h>

static Session page;
static unsigned char settings[70];
static const dheader_t *level;
static unsigned levelBytes;
static float camera[6];

int SpBrowserOpen(const dheader_t *map, int bytes)
{
    char line[80], name[48], script[64];
    unsigned skill;
    if (page.mission || !fgets(line,sizeof(line),stdin) ||
        sscanf(line,"%47[a-z0-9_-] %u",name,&skill) != 2 ||
        fread(settings,1,sizeof(settings),stdin) != sizeof(settings) ||
        !SpCampaignActors(map,bytes,NavCollision) || !SpConfigureSave(skill,settings))
        return 2;
    SpSetLineTrace(SpLine);
    SpSetMaskedLine(SpLineMask);
    snprintf(script,sizeof(script),"maps/%s",name);
    page.mission = SpMissionStart(script);
    if (!page.mission) return 2;
    page.collision = page.profile = 1;
    memcpy(page.choices,settings+60,sizeof(page.choices));
    page.mission->contact = SpContactBrush;
    BG_RegisterDvars();
    SpPlayerInit(&page.player,page.mission->world);
    SpHost *h = page.mission->world->host;
    h->context = &page;
    SpSyncLinks(h);
    SpFrame *opening = SpFreeze(h);
    if (!opening) return 2;
    Events(opening,&page);
    free(opening);
    level = map;
    levelBytes = bytes;
    return 0;
}

EMSCRIPTEN_KEEPALIVE const float *SpBrowserCamera(void)
{
    SpHost *h = page.mission->world->host;
    memcpy(camera,h->state.eye,3*sizeof(float));
    camera[3] = h->state.viewAngles[1];
    camera[4] = h->state.viewAngles[0];
    camera[5] = h->state.tick;
    return camera;
}

EMSCRIPTEN_KEEPALIVE const char *SpBrowserMessage(void)
{
    SpMission *m = page.mission;
    if (m->stop) return m->stop;
    if (*m->display.menu) return m->display.menu;
    return m->display.hint;
}

EMSCRIPTEN_KEEPALIVE int SpBrowserStep(int keys, float yaw, float pitch, unsigned reply)
{
    SpMission *m = page.mission;
    if (!m || m->stop || !isfinite(yaw) || !isfinite(pitch)) return -1;
    if (*m->display.menu && reply && !Answer(&page,reply)) return -1;
    SpInput *in = &page.player.input;
    in->forward = ((keys & 1) - !!(keys & 2))*127;
    in->right = (!!(keys & 8) - !!(keys & 4))*127;
    in->use = !!(keys & 16);
    in->buttons = (keys & 32 ? 0x400 : 0) | (keys & 64 ? 0x200 : 0) |
                  (keys & 128 ? 0x100 : 0) | !!(keys & 256);
    in->yaw = remainderf(in->yaw+yaw,360);
    in->pitch = fminf(85,fmaxf(-85,in->pitch+(m->display.inverted ? -pitch : pitch)));
    if (!Advance(&page) || m->stop) return -1;
    if (m->world->bodies[0].dead || SpMissionOutcome() < 0) return 2;
    if (SpMissionOutcome() > 0) return 1;
    return m->display.transition ? 3 : 0;
}

/* Return offsets into the loaded BSP, all bounded by the validated lumps.
   Keep the disk layout on the C side, even on a 32-bit WebAssembly host. */
EMSCRIPTEN_KEEPALIVE const unsigned *SpBrowserMesh(void)
{
    static unsigned data[6];
    if (!level) return NULL;
    if (data[0]) return data;
    const byte *base = (const byte *)level;
    const lump_t *l = level->lumps;
    static const int required[] = {0,1,7,8,9,35};
    for (unsigned i = 0; i < sizeof(required)/sizeof(*required); ++i) {
        const lump_t *part = l+required[i];
        if ((unsigned)part->fileofs > levelBytes ||
            (unsigned)part->filelen > levelBytes-part->fileofs) return NULL;
    }
    if (l[1].filelen % 4194304 || l[0].filelen % sizeof(dmaterial_t) ||
        l[35].filelen < (int)sizeof(dmodel_t) ||
        l[8].filelen % sizeof(DiskGfxVertex) || l[9].filelen % sizeof(unsigned short) ||
        l[7].filelen % sizeof(DiskTriangleSoup)) return NULL;
    const dmodel_t *world = (const void *)(base+l[35].fileofs);
    const DiskTriangleSoup *soups = (const void *)(base+l[7].fileofs);
    const unsigned short *index = (const void *)(base+l[9].fileofs);
    unsigned nv = l[8].filelen/sizeof(DiskGfxVertex), ni = l[9].filelen/sizeof(*index);
    unsigned ns = l[7].filelen/sizeof(*soups);
    if ((unsigned)world->firstTriangle > ns ||
        (unsigned)world->numTriangles > ns-world->firstTriangle || !nv || !ni) return NULL;
    unsigned *indices = calloc(ni,sizeof(*indices)), count = 0;
    float *vertices = calloc(nv,9*sizeof(float));
    if (!indices || !vertices) return NULL;
    const DiskGfxVertex *v = (const void *)(base+l[8].fileofs);
    for (int i = 0; i < world->numTriangles; ++i) {
        const DiskTriangleSoup *s = soups+world->firstTriangle+i;
        if (s->materialIndex >= l[0].filelen/sizeof(dmaterial_t)) return NULL;
        const dmaterial_t *materials = (const void *)(base+l[0].fileofs);
        if (!strncmp(materials[s->materialIndex].material,"sky_",4)) continue;
        if ((unsigned)s->firstIndex > ni || s->indexCount > ni-s->firstIndex ||
            s->indexCount > ni-count || (unsigned)s->firstVertex > nv ||
            s->vertexCount > nv-s->firstVertex) return NULL;
        for (int k = 0; k < s->indexCount; ++k) {
            unsigned j = index[s->firstIndex+k];
            if (j >= s->vertexCount) return NULL;
            indices[count++] = s->firstVertex+j;
        }
        for (int k = 0; k < s->vertexCount; ++k) {
            unsigned j = s->firstVertex+k;
            memcpy(vertices+9*j,v[j].xyz,sizeof(vec3_t));
            vertices[9*j+3] = v[j].lmapCoord[0];
            vertices[9*j+4] = v[j].lmapCoord[1];
            vertices[9*j+5] = s->lightmapIndex;
            vertices[9*j+6] = v[j].texCoord[0];
            vertices[9*j+7] = v[j].texCoord[1];
            vertices[9*j+8] = s->materialIndex;
        }
    }
    /* As in the fixed-function renderer, the low-resolution coefficient
       planes each supply one channel. The final plane is sun visibility. */
    unsigned pages = l[1].filelen/4194304;
    byte *lighting = calloc(pages,1048576);
    if (pages && !lighting) return NULL;
    for (unsigned n = 0; n < pages; ++n) {
        const byte *src = base+l[1].fileofs+n*4194304;
        byte *dest = lighting+n*1048576;
        for (unsigned i = 0; i < 512*512; ++i) {
            for (unsigned c = 0; c < 3; ++c) dest[4*i+c] = src[c*1048576+4*i];
            dest[4*i+3] = src[3*1048576+(i/512)*2048+(i%512)*2];
        }
    }
    data[0] = (uintptr_t)vertices;
    data[1] = nv;
    data[2] = (uintptr_t)indices;
    data[3] = count;
    data[4] = (uintptr_t)lighting;
    data[5] = pages;
    return data;
}
