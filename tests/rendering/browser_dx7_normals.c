/* Reference pixels sampled from the native Mac fixed-function lighting path. */
#include "Mac/DirectX_9/CDirect3DDevice.c"
#include <assert.h>
#include <stdio.h>

int main(void)
{
    static DeviceImpl device;
    const CDirect3DDevice *d = (const CDirect3DDevice *)&device;
    static const struct {
        float xx, xy, yx, yy, zz;
        float normal[3];
        byte expectedRed[2];
    } cases[] = {
        {1, 0, 0, 1, 1, {0.6f, 0.8f, 0}, {77, 77}},
        {2, 0, 0, 2, 2, {0.6f, 0.8f, 0}, {38, 77}},
        {2, 0, 0, 1, 2, {0.6f, 0.8f, 0}, {38, 45}},
        {0, -2, 1, 0, 2, {0.6f, 0.8f, 0}, {102, 119}},
        {-2, 0, 0, 1, 2, {0.6f, 0.8f, 0}, {0, 0}},
        {1, 0, 0, 1, 1, {0.3f, 0.4f, 0}, {38, 77}},
        {2, 0, 0, 1, 2, {0.3f, 0.4f, 0}, {19, 45}},
    };

    webLights[0].Diffuse.r = 0.5f;
    webLights[0].Direction.x = -1;
    webLightEnabled[0] = 1;
    for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); ++i) {
        float world[16] = {
            cases[i].xx, cases[i].xy, 0, 0,
            cases[i].yx, cases[i].yy, 0, 0,
            0, 0, cases[i].zz, 0,
            11, -4, 1, 1
        };
        Web_SetDx7NormalMatrix(world);
        for (DWORD normalize = 0; normalize <= 1; ++normalize) {
            byte rgba[] = {255, 255, 255, 128};
            DWORD actual = 2;
            CDirect3DDevice_SetRenderState(d, D3DRS_NORMALIZENORMALS, normalize);
            CDirect3DDevice_GetRenderState(d, D3DRS_NORMALIZENORMALS, &actual);
            assert(actual == normalize);
            Web_LightDx7Color(rgba, cases[i].normal);
            assert(rgba[0] == cases[i].expectedRed[normalize]);
            assert(rgba[1] == 0 && rgba[2] == 0 && rgba[3] == 128);
        }
    }
    puts("DX7 normal transforms and render states matched all 14 reference samples");
    return 0;
}
