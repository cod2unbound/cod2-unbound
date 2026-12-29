/* Share the objective dial, including its aspect correction and player
   heading. A removed, hidden or destroyed vehicle has no live marker. */
#include "vehicle.h"

static void VehicleCompass(SpWorld *world, const SpFrame *f)
{
    int dial = 0;
    for (unsigned i = 0; i < f->count; ++i) {
        const SpPose *pose = f->poses+i;
        SpVehicleView view;
        if (!SpVehicleViewFor(world,pose->id,&view) || !view.compass ||
            pose->id.generation == world->vehicle.generation) continue;
        float x = pose->origin[0]-f->state.eye[0], y = pose->origin[1]-f->state.eye[1];
        if (!dial) {
            for (int j = 0; j < 32; ++j) {
                float a = j*(float)M_PI/16;
                Rect(55-30*sinf(a)*sy/sx,421-30*cosf(a),1,j%8 ? 1 : 3,light,white);
            }
            Text("N",55-21*cosf(f->state.player.yaw)*sy/sx,425-21*sinf(f->state.player.yaw),.45f,light,1);
            dial = 1;
        }
        float bearing = atan2f(y,x)-f->state.player.yaw;
        Rect(53-25*sinf(bearing)*sy/sx,419-25*cosf(bearing),4,4,light,white);
    }
}
