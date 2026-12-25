/* Capture the actual WebGL arguments without starting a graphics context. */
#define glPolygonOffset recordOffset
#include "Mac/DirectX_9/CDirect3DDevice.c"
#include <stdio.h>

static int enabled;
static float slope, units;

void webgl2_glEnable(unsigned int cap) { enabled = cap == 0x8037; }
void webgl2_glDisable(unsigned int cap) { if (cap == 0x8037) enabled = 0; }
void recordOffset(float factor, float constant)
{
    slope = factor;
    units = constant;
}

int main(void)
{
    /* The projection converts [0,w] to [-w,w], so 1/65536 spans
     * 256 steps in the 24-bit window depth buffer. */
    for (int i = 1; i <= 3; ++i) {
        g_slopeScaleDepthBias = -(float)i;
        g_depthBias = -(float)i / 65536.0f;
        CDirect3DDevice_ApplyDepthBias();
        if (!enabled || slope != -i || units != -256 * i) {
            fprintf(stderr, "Offset %d gave slope %g and units %g\n", i, slope, units);
            return 1;
        }
    }
    g_slopeScaleDepthBias = g_depthBias = 0.0f;
    CDirect3DDevice_ApplyDepthBias();
    return enabled;
}
