#include "drive.h"
#include <string.h>
#include <stdio.h>
#define CHECK(x) do { if (!(x)) { fprintf(stderr,"driver failed at line %d\n",__LINE__); return 1; } } while (0)
int main(void)
{
    /* This bearing differs by one float step with the Mac single-precision routine. */
    CHECK(SpDriveAngle(71,6) == 0x1.54ada8p+6f);
    CHECK(SpDriveAngle(-71,6) == -0x1.54ada8p+6f);
    CHECK(SpDriveRange((float[]){0,1,.001f},2000) > 1600);
    CHECK(SpDriveRange((float[]){0,1,.001f},900) == 900);
    CHECK(SpDriveRange((float[]){10,500,1},900) == 500);
    float eye[] = {2,3,4}, axis[] = {0,1,0,-1,0,0,0,0,1};
    float p[] = {2,13,4};
    CHECK(SpInFrame(eye,axis,p,90,60,0));
    CHECK(SpInFrame(eye,axis,p,90,60,.9f));
    p[0] = 6;
    p[2] = 8;
    CHECK(SpInFrame(eye,axis,p,90,60,0));
    CHECK(!SpInFrame(eye,axis,p,90,60,.9f));
    p[2] = 4;
    p[0] = 9;
    CHECK(!SpInFrame(eye,axis,p,45,60,0));
    p[2] = 11;
    CHECK(!SpInFrame(eye,axis,p,90,60,0));
    p[1] = -20;
    CHECK(!SpInFrame(eye,axis,p,90,60,0));
    SpTactics t = {0};
    SpObservation o = {.tick=100,.armed=1,.seen=1,.aimPitch=5,.aimYaw=63,.clip=8,.reserve=20};
    SpControls c = {0,12,"w"};
    SpReact(&t,&o,&c);
    CHECK(!strcmp(c.keys,"hf") && c.yaw == 63 && c.pitch == 5);
    c = (SpControls){0,12,"z"};
    SpReact(&t,&o,&c);
    CHECK(!strcmp(c.keys,"zhf"));
    o.seen = 0;
    c = (SpControls){0,45,"w"};
    SpReact(&t,&o,&c);
    CHECK(!strcmp(c.keys,"w") && c.yaw == 45);
    o.reloading = 1;
    SpReact(&t,&o,&c);
    CHECK(!strcmp(c.keys,"c"));
    o.reloading = 0;
    o.clip = 2;
    o.tick += 13;
    SpReact(&t,&o,&c);
    CHECK(!strcmp(c.keys,"cr"));
    o.warning = 1;
    o.clip = 0;
    SpReact(&t,&o,&c);
    CHECK(!strcmp(c.keys,"scr"));
    o.warning = 0;
    o.tick += 10;
    SpReact(&t,&o,&c);
    CHECK(!strcmp(c.keys,"zr") && c.yaw == o.yaw+8);
    o.tick += 5;
    o.use = o.plant = 1;
    SpReact(&t,&o,&c);
    CHECK(!strcmp(c.keys,"e"));
    ++o.tick;
    SpReact(&t,&o,&c);
    CHECK(!strcmp(c.keys,"s"));
    o.reply = 'n';
    SpReact(&t,&o,&c);
    CHECK(!strcmp(c.keys,"n"));
    t = (SpTactics){0};
    o = (SpObservation){.tick=100,.armed=1,.seen=1,.clip=25};
    for (unsigned i=0; i<32; ++i,++o.tick) {
        CHECK(!SpReposition(&t,&o));
        SpReact(&t,&o,&c);
    }
    CHECK(SpReposition(&t,&o));
    o.seen = 0;
    SpReact(&t,&o,&c);
    o.tick += 15;
    CHECK(SpReposition(&t,&o));
    ++o.tick;
    CHECK(!SpReposition(&t,&o));
    o.warning = 1;
    t.fire = 32;
    CHECK(!SpReposition(&t,&o));
    /* A prone turn into a wall can leave the view fixed indefinitely. */
    t = (SpTactics){0};
    o = (SpObservation){.tick=40,.warning=1,.yaw=71};
    for (; o.tick <= 55; ++o.tick) SpReact(&t,&o,&c);
    CHECK(!strcmp(c.keys,"c") && c.yaw == 79);
    for (; o.tick <= 68; ++o.tick) {
        o.yaw = c.yaw;
        SpReact(&t,&o,&c);
    }
    CHECK(!strcmp(c.keys,"z"));
    return 0;
}
