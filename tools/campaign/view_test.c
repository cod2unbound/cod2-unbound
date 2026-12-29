/* A synthetic wall, independent of any game file. */
#include "probe.h"
#include <stddef.h>

typedef struct {
    dheader_t header;
    dmodel_t world;
    DiskTriangleSoup surface;
    DiskGfxVertex vertices[3];
    unsigned short indices[3];
} Fixture;

int main(void)
{
    Fixture f = {0};
#define LUMP(n, member) f.header.lumps[n] = (lump_t){sizeof(f.member), offsetof(Fixture, member)}
    LUMP(35, world);
    LUMP(7, surface);
    LUMP(8, vertices);
    LUMP(9, indices);
    f.world.numTriangles = 1;
    f.surface.indexCount = f.surface.vertexCount = 3;
    f.indices[1] = 1;
    f.indices[2] = 2;
    f.vertices[0] = (DiskGfxVertex){.xyz = {96, 24, 36}};
    f.vertices[1] = (DiskGfxVertex){.xyz = {96,-24, 36}};
    f.vertices[2] = (DiskGfxVertex){.xyz = {96,  0, 84}};
    Player player = {0};
    Frame near = Draw(&f.header, &player, 0);
    if (near.pixels != 1152)
        return 1;
    player.feet[0] = -96;
    Frame far = Draw(&f.header, &player, 0);
    if (far.pixels != 288 || far.hash == near.hash)
        return 2;
    player.feet[0] = 100;
    if (Draw(&f.header, &player, 0).pixels)
        return 3;
    player.feet[0] = 0;
    f.vertices[0].xyz[0] = -10;
    if (!Draw(&f.header, &player, 0).pixels)
        return 4;
    puts("PASS: projection, near clipping and behind-camera rejection");
    return 0;
}
