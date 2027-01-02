#include "picture.h"
#include "probe.h"
#include "overlay.h"

extern void CL_AddPolyToScene(MaterialHandle, unsigned short, unsigned short, const GfxWorldVertex *);

/* Extrude a camera-facing ribbon in world space so walls occlude it. */
void CallsDrawTracers(const SpPresentation *ui, unsigned tick, const refdef_t *camera)
{
    for (unsigned i = 0; i < SP_TRACERS && i < ui->tracerCount; ++i) {
        vec3_t p[2], side, dir;
        if (tick+spDrawTime.fraction-1 < ui->tracers[i].began) continue;
        if (!SpTracerSegment(ui->tracers+i,tick+spDrawTime.fraction-1,p[0],p[1])) continue;
        float x = 0, y = 0;
        for (int k = 0; k < 3; ++k) {
            dir[k] = p[1][k]-p[0][k];
            x += camera->viewaxis[1][k]*dir[k];
            y += camera->viewaxis[2][k]*dir[k];
        }
        float length = hypotf(x,y);
        if (!length) continue;
        for (int k = 0; k < 3; ++k)
            side[k] = (y*camera->viewaxis[1][k]-x*camera->viewaxis[2][k])/length;
        GfxWorldVertex v[4] = {0};
        for (int j = 0; j < 4; ++j) {
            const float *point = p[j < 2];
            float dx = point[0]-camera->vieworg[0], dy = point[1]-camera->vieworg[1];
            float distance = hypotf(hypotf(dx,dy),point[2]-camera->vieworg[2]);
            float width = .8f*fmaxf(1,fminf(50,(distance-5000)*50/25000));
            int positive = j == 0 || j == 3;
            for (int k = 0; k < 3; ++k)
                v[j].xyz[k] = point[k]+(positive ? width : -width)*side[k];
            v[j].color.packed = 0xffffffff;
            v[j].texCoord[0] = j < 2;
            v[j].texCoord[1] = positive;
        }
        CL_AddPolyToScene(SpHudMaterial("gfx/misc/tracer",6),0x1f,4,v);
    }
}
