/* Does Clear reach the stencil of a depth texture in the Metal library (issue 61)?
 *
 * Built by run_metal_stencil_clear.sh, run as: metal_stencil_clear <libd3d9metal.dylib>.
 * It opens no window. A quad drawn only where the stencil holds the cleared value must
 * paint, and one drawn only where it holds the value of the clear before must not. The
 * first clear opens the pass, the second follows a draw: the library does each its own way. */
#import <QuartzCore/QuartzCore.h>
#include <dlfcn.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

#include "d3d9metal.h"

enum { SIZE = 64, HWND_VALUE = 0x51570001 };
static const uint32_t RED = 0xffff0000u, GREEN = 0xff00ff00u, BLUE = 0xff0000ffu;
typedef struct { uint32_t w, h, format, count, msType, msQuality, swap; void *hwnd;
    uint32_t windowed, autoDepth, autoFormat, flags, refresh, interval; } Present;
typedef struct { int32_t pitch; void *bits; } Locked;
typedef struct { float x, y, z, rhw; uint32_t colour; } Vertex;
static CAMetalLayer *layer;

#define METHOD(object, slot, ...) ((int32_t (*)(void *, ##__VA_ARGS__))(*(void ***)(object))[slot])
#define CHECK(call) do { int32_t hr = (call); if (hr < 0) { \
    fprintf(stderr, "line %d: %s = %#x\n", __LINE__, #call, (unsigned)hr); exit(2); } } while (0)

static void *HostLayer(void *user, void *hwnd, uint32_t *w, uint32_t *h)
{ (void)user; (void)hwnd; *w = *h = SIZE; return (__bridge void *)layer; }
static void *HostAlloc(void *user, size_t size, size_t align)
{ void *p = NULL; (void)user; return posix_memalign(&p, align < 8 ? 8 : align, size) ? NULL : p; }
static void HostFree(void *user, void *p, size_t size) { (void)user; (void)size; free(p); }

static void State(void *device, uint32_t state, uint32_t value)
{ CHECK(METHOD(device, 57, uint32_t, uint32_t)(device, state, value)); }

static void Quad(void *device, uint32_t colour)
{
    const Vertex v[6] = { {0, 0, .5f, 1, colour}, {SIZE, 0, .5f, 1, colour}, {0, SIZE, .5f, 1, colour},
                          {SIZE, 0, .5f, 1, colour}, {SIZE, SIZE, .5f, 1, colour}, {0, SIZE, .5f, 1, colour} };
    CHECK(METHOD(device, 83, uint32_t, uint32_t, const void *, uint32_t)(device, 4, 2, v, sizeof v[0]));
}

static uint32_t Centre(void *device, void *target, void *copy)
{
    Locked lock; uint32_t value;
    CHECK(METHOD(device, 32, void *, void *)(device, target, copy));
    CHECK(METHOD(copy, 13, Locked *, const void *, uint32_t)(copy, &lock, NULL, 0x10));
    value = *(uint32_t *)((char *)lock.bits + SIZE / 2 * lock.pitch + SIZE / 2 * 4);
    CHECK(METHOD(copy, 14)(copy));
    return value | 0xff000000u;
}

int main(int argc, char **argv)
{
    static const struct { uint32_t code; const char *name; } formats[] = { {75, "D24S8"}, {0x5a544e49, "INTZ"} };
    static const struct { int afterDraw; uint32_t stored, other; } frames[] = { {0, 0x5c, 0xa3}, {1, 0xa3, 0x5c} };
    D3D9MetalHost host = { sizeof host, NULL, HostLayer, HostAlloc, HostFree, NULL, NULL, 0x10de, 0x0611, NULL, NULL, 0 };
    Present present = { SIZE, SIZE, 21, 1, 0, 0, 1, (void *)HWND_VALUE, 1, 0, 0, 0, 0, 0x80000000u };
    void *library, *d3d, *device, *target, *copy;
    int bad = 0;

    if (argc != 2 || !(library = dlopen(argv[1], RTLD_NOW | RTLD_LOCAL))) {
        fprintf(stderr, "metal_stencil_clear: %s\n", argc == 2 ? dlerror() : "give the library's path");
        return 2;
    }
    setenv("MTLD3D_CONFIG", "shader.asyncCompile = false; shaderCache.enable = false", 1);
    layer = [CAMetalLayer layer];
    layer.bounds = CGRectMake(0, 0, SIZE, SIZE);
    if (((int (*)(const D3D9MetalHost *))dlsym(library, "d3d9metal_init"))(&host) != 0 ||
        !(d3d = ((void *(*)(unsigned))dlsym(library, "d3d9metal_Direct3DCreate9"))(32)))
        return 2;
    CHECK(METHOD(d3d, 16, uint32_t, uint32_t, void *, uint32_t, void *, void **)
          (d3d, 0, 1, (void *)HWND_VALUE, 0x40, &present, &device));
    CHECK(METHOD(device, 28, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t, int32_t, void **, void *)
          (device, SIZE, SIZE, 21, 0, 0, 0, &target, NULL));
    CHECK(METHOD(device, 36, uint32_t, uint32_t, uint32_t, uint32_t, void **, void *)
          (device, SIZE, SIZE, 21, 2, &copy, NULL));
    CHECK(METHOD(device, 37, uint32_t, void *)(device, 0, target));
    CHECK(METHOD(device, 89, uint32_t)(device, 0x44)); /* transformed position and colour */
    State(device, 22, 1);   /* no culling */
    State(device, 137, 0);  /* no lighting */
    State(device, 7, 0);    /* no depth test */
    for (int f = 0; f < 2; f++) {
        void *texture, *surface;
        CHECK(METHOD(device, 23, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t, void **, void *)
              (device, SIZE, SIZE, 1, 2, formats[f].code, 0, &texture, NULL));
        CHECK(METHOD(texture, 18, uint32_t, void **)(texture, 0, &surface));
        CHECK(METHOD(device, 39, void *)(device, surface));
        for (int i = 0; i < 2; i++) {
            uint32_t seen;
            CHECK(METHOD(device, 43, uint32_t, const void *, uint32_t, uint32_t, float, uint32_t)
                  (device, 0, NULL, 1, 0xff000000u, 1.0f, 0));
            CHECK(METHOD(device, 41)(device));
            State(device, 52, 0);
            if (frames[i].afterDraw)
                Quad(device, RED);
            CHECK(METHOD(device, 43, uint32_t, const void *, uint32_t, uint32_t, float, uint32_t)
                  (device, 0, NULL, 6, 0, 1.0f, frames[i].stored));
            State(device, 52, 1); State(device, 56, 3); /* stencil on, equal */
            State(device, 57, frames[i].stored); Quad(device, GREEN);
            State(device, 57, frames[i].other); Quad(device, BLUE);
            CHECK(METHOD(device, 42)(device));
            seen = Centre(device, target, copy);
            printf("%s, clear %s: %08x %s\n", formats[f].name, frames[i].afterDraw ? "after a draw" : "first",
                   seen, seen == GREEN ? "PASS" : "FAIL");
            bad |= seen != GREEN;
        }
        CHECK(METHOD(device, 39, void *)(device, NULL));
        METHOD(surface, 2)(surface); METHOD(texture, 2)(texture);
    }
    return bad;
}
