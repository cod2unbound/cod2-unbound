/* CPU diagnostic view of the BSP world. No display, shader or asset cache. */
#include "probe.h"

enum { W = 192, H = 108, PAGE = 1024 * 1024 * 4 };
static float depth[H][W];
static byte image[H][W];

typedef struct {
    float x, y, z, u, v;
} ViewVertex;

static float Edge(ViewVertex a, ViewVertex b, float x, float y)
{
    return (b.x-a.x)*(y-a.y) - (b.y-a.y)*(x-a.x);
}

static ViewVertex Project(ViewVertex a)
{
    a.z = 1 / a.z;
    a.x = W/2 + W/2 * a.x * a.z;
    a.y = H/2 - W/2 * a.y * a.z;
    a.u *= a.z;
    a.v *= a.z;
    return a;
}

static void Triangle(ViewVertex a, ViewVertex b, ViewVertex c, const byte *light, float shade)
{
    a = Project(a);
    b = Project(b);
    c = Project(c);
    float area = Edge(a, b, c.x, c.y);
    if (fabsf(area) < 0.0001f)
        return;
    float x0 = fminf(a.x, fminf(b.x, c.x)), x1 = fmaxf(a.x, fmaxf(b.x, c.x));
    float y0 = fminf(a.y, fminf(b.y, c.y)), y1 = fmaxf(a.y, fmaxf(b.y, c.y));
    if (x0 >= W || y0 >= H || x1 < 0 || y1 < 0)
        return;
    for (int y = (int)fmaxf(y0, 0); y < H && y <= y1; y++) {
        for (int x = (int)fmaxf(x0, 0); x < W && x <= x1; x++) {
            float s = Edge(b, c, x+.5f, y+.5f) / area;
            float t = Edge(c, a, x+.5f, y+.5f) / area;
            float r = 1 - s - t;
            if (s < 0 || t < 0 || r < 0)
                continue;
            float z = s*a.z + t*b.z + r*c.z;
            if (z <= depth[y][x])
                continue;
            depth[y][x] = z;
            float brightness = shade;
            if (light) {
                int u = (int)fminf(1023, fmaxf(0, 1024*(s*a.u + t*b.u + r*c.u)/z));
                int v = (int)fminf(1023, fmaxf(0, 1024*(s*a.v + t*b.v + r*c.v)/z));
                const byte *texel = light + 4*(1024*v + u);
                brightness *= .4f + (texel[0] + texel[1] + texel[2]) / 300.f;
            }
            image[y][x] = (byte)fminf(255, brightness);
        }
    }
}

/* Clip against the near plane before dividing by depth. */
static void Clip(ViewVertex p[3], const byte *light, float shade)
{
    ViewVertex out[4];
    int n = 0;
    for (int i = 0; i < 3; i++) {
        ViewVertex a = p[i], b = p[(i+1)%3];
        if (a.z >= 1)
            out[n++] = a;
        if ((a.z >= 1) != (b.z >= 1)) {
            float t = (1-a.z) / (b.z-a.z);
            out[n++] = (ViewVertex){a.x+t*(b.x-a.x), a.y+t*(b.y-a.y), 1,
                               a.u+t*(b.u-a.u), a.v+t*(b.v-a.v)};
        }
    }
    for (int i = 2; i < n; ++i)
        Triangle(out[0], out[i-1], out[i], light, shade);
}

Frame Draw(const dheader_t *map, const Player *p, int show)
{
    const byte *base = (const byte *)map;
    const lump_t *l = map->lumps;
    const dmodel_t *world = (const void *)(base + l[35].fileofs);
    const DiskTriangleSoup *surfaces = (const void *)(base + l[7].fileofs);
    const DiskGfxVertex *vertices = (const void *)(base + l[8].fileofs);
    const unsigned short *indices = (const void *)(base + l[9].fileofs);
    float cs = cosf(p->yaw), sn = sinf(p->yaw);
    memset(depth, 0, sizeof(depth));
    memset(image, 0, sizeof(image));
    if (l[35].filelen < (int)sizeof(*world) || !world->numTriangles)
        return (Frame){0};
    for (int i = world->firstTriangle; i < world->firstTriangle + world->numTriangles; ++i) {
        const DiskTriangleSoup *s = &surfaces[i];
        const byte *light = s->lightmapIndex < l[1].filelen / PAGE ?
            base + l[1].fileofs + s->lightmapIndex * PAGE : NULL;
        for (int j = 0; j + 2 < s->indexCount; j += 3) {
            ViewVertex points[3];
            float shade = 0;
            int k;
            for (k = 0; k < 3; k++) {
                const DiskGfxVertex *v = vertices + s->firstVertex + indices[s->firstIndex+j+k];
                float dx = v->xyz[0]-p->feet[0], dy = v->xyz[1]-p->feet[1];
                float dz = v->xyz[2]-p->feet[2]-60;
                if (!(fabsf(dx) < 1e6f && fabsf(dy) < 1e6f && fabsf(dz) < 1e6f))
                    break;
                points[k] = (ViewVertex){sn*dx-cs*dy, dz, cs*dx+sn*dy, v->lmapCoord[0], v->lmapCoord[1]};
                shade += 35 + 14*v->normal[2] + 8*v->normal[0] - 5*v->normal[1];
            }
            if (k == 3)
                Clip(points, light, fmaxf(16, shade));
        }
    }
    Frame frame = {0, 2166136261u};
    for (int y = 0; y < H; ++y) {
        for (int x = 0; x < W; ++x) {
            frame.pixels += depth[y][x] > 0;
            frame.hash = (frame.hash ^ image[y][x]) * 16777619u;
            if (show && y % 4 == 0 && x % 2 == 0)
                putchar(" .:-=+*#%@"[image[y][x]*10/256]);
        }
        if (show && y % 4 == 0)
            putchar('\n');
    }
    if (show)
        fflush(stdout);
    return frame;
}
