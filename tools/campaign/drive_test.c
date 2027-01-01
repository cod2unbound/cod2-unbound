#include "drive.h"
#include <string.h>
#include <stdio.h>
#define CHECK(x) do { if (!(x)) { fprintf(stderr,"driver failed at line %d\n",__LINE__); return 1; } } while (0)
static int Floor(void *context, const float *from, const float *to, int stance)
{
    return stance != (NAV_PLAYER|NAV_STAND) || to[2] <= from[2] || *(int *)context;
}

int main(void)
{
    SpLeg route[] = {{.ticks=30},{.ticks=2,.point={-75,0,-1},.radius=14,.keys="wx"},
                     {.ticks=5,.point={0,0,-1},.radius=-1,.keys="hf"}};
    unsigned leg = 0;
    SpObservation exposed = {.tick=29,.warning=1,.seen=1,.pitch=3};
    SpControls step;
    /* Climb east while looking up the stairs to the north. */
    SpLeg stairs = {.keys="c",.facing=1,.yaw=95,.pitch=-8};
    SpDriveWalk(&stairs,0,0,&step);
    CHECK(step.yaw == 90 && step.pitch == -8 && !strcmp(step.keys,"dc"));
    stairs.yaw = -50;
    SpDriveWalk(&stairs,5,0,&step);
    CHECK(step.yaw == -40 && !strcmp(step.keys,"wac"));
    stairs.yaw = 180;
    SpDriveWalk(&stairs,0,0,&step);
    CHECK(step.yaw == 180 && !strcmp(step.keys,"sc"));
    stairs.yaw = -179;
    SpDriveWalk(&stairs,179,0,&step);
    CHECK(step.yaw == 179 && !strcmp(step.keys,"wc"));
    SpDriveWalk(&stairs,179,1,&step);
    CHECK(!strcmp(step.keys,"c"));
    SpLeg street = {.keys=".",.ticks=1570,.facing=1,.yaw=95,.pitch=-4};
    step = (SpControls){0,0,"wc"};
    SpDrivePathView(&street,0,&step);
    CHECK(step.yaw == 90 && step.pitch == -4 && !strcmp(step.keys,"dc"));
    step = (SpControls){0,0,"wz"};
    SpDrivePathView(&street,0,&step);
    CHECK(step.yaw == 90 && !strcmp(step.keys,"dz"));
    /* Face the ladder, vault or obstacle until the approach is clear. */
    step = (SpControls){-55,0,"w"};
    SpDrivePathView(&street,0,&step);
    CHECK(step.yaw == 0 && step.pitch == -55 && !strcmp(step.keys,"w"));
    step = (SpControls){0,0,"wx"};
    SpDrivePathView(&street,0,&step);
    CHECK(step.yaw == 0 && !strcmp(step.keys,"wx"));
    step = (SpControls){0,0,"w"};
    SpDrivePathView(&street,8,&step);
    CHECK(step.yaw == 0 && !strcmp(step.keys,"w"));
    SpDrivePathView(&street,7,&step);
    CHECK(step.yaw == 90 && !strcmp(step.keys,"d"));
    stairs.facing = 0;
    SpDriveWalk(&stairs,0,0,&step);
    CHECK(step.yaw == 0 && step.pitch == 0 && !strcmp(step.keys,"wc"));
    CHECK(!SpDriveMove(route,3,&leg,&exposed,&step) && !leg);
    exposed.tick++;
    CHECK(SpDriveMove(route,3,&leg,&exposed,&step) && leg == 1 && route[1].ticks == 1);
    CHECK(!strcmp(step.keys,"wx") && step.yaw == -75 && step.pitch == 3);
    exposed.reply = 'n';
    CHECK(!SpDriveMove(route,3,&leg,&exposed,&step) && route[1].ticks == 1);
    exposed.reply = 0;
    CHECK(SpDriveMove(route,3,&leg,&exposed,&step) && leg == 2);
    CHECK(!SpDriveMove(route,3,&leg,&exposed,&step) && route[2].ticks == 5);
    /* A prone turn can stop short even after the requested yaw has
       reached the target. A turret instead tracks the commanded aim. */
    SpObservation onFoot = {.pitch=5,.yaw=118}, atGun = onFoot;
    atGun.mounted = 1;
    SpLeg aim = {.ticks=20,.radius=-1,.keys="hf"};
    onFoot.armed = atGun.armed = 1;
    CHECK(SpDriveScan(&onFoot,&aim) && !SpDriveScan(&atGun,&aim));
    CHECK(SpDriveScan(&atGun,NULL));
    aim.radius = 1;
    CHECK(SpDriveScan(&atGun,&aim));
    aim.radius = 0;
    CHECK(SpDriveScan(&atGun,&aim));
    const float view[] = {-4,8.13f,0};
    SpDriveFacing(&onFoot,view);
    SpDriveFacing(&atGun,view);
    CHECK(onFoot.yaw == view[1] && onFoot.pitch == view[0]);
    CHECK(atGun.yaw == 118 && atGun.pitch == 5);
    /* A turret can start just below a full turn and slew past it.
       A horizontal mouse movement must leave the elevation alone. */
    atGun.pitch = 359.912109375f;
    SpDriveFacing(&atGun,view);
    CHECK(atGun.pitch == -.087890625f && atGun.yaw == 118);
    atGun.pitch = 362.912109375f;
    SpDriveFacing(&atGun,view);
    CHECK(atGun.pitch == 2.912109375f && atGun.yaw == 118);
    SpDriveFacing(&onFoot,(float[]){355,365,0});
    CHECK(onFoot.pitch == -5 && onFoot.yaw == 5);
    SpInventory inv = {.selected=1,.current=1,.slots={1,2}};
    inv.items[1].owned = inv.items[2].owned = 1;
    CHECK(!SpDriveSwap(&inv));
    inv.items[2].reserve = 10;
    CHECK(SpDriveSwap(&inv) == 2);
    inv.selected = 2;
    CHECK(!SpDriveSwap(&inv));
    inv.items[1].clip = 1;
    inv.current = 2;
    CHECK(SpDriveSwap(&inv) == 1);
    int blocked = 0;
    Nav graph = {.trace=Floor,.context=&blocked};
    float feet[] = {0,0,0}, mark[] = {1,1,107};
    /* A tight turn at the barn approach carried the player around
       the next waypoint. Brake without relaxing its arrival radius. */
    const float barn[] = {2096,272,72}, at[] = {2140,272,20};
    CHECK(SpDriveCoast((float[]){2141,264,20},at,barn));
    CHECK(!SpDriveCoast((float[]){2148,272,20},at,barn));
    CHECK(!SpDriveCoast((float[]){2140,271,20},at,barn));
    CHECK(!SpDriveCoast((float[]){2141,264,20},at,feet));
    SpWalkProgress walk = {0};
    for (int i = 0; i < 64; ++i)
        CHECK(!SpDriveLoop(&walk,(float[]){i%2 ? 80 : 0,0,0},1));
    CHECK(SpDriveLoop(&walk,feet,1));
    for (int i = 0; i < 130; ++i)
        CHECK(!SpDriveLoop(&walk,(float[]){0,0,3*i},1));
    for (int i = 0; i < 150; ++i)
        CHECK(!SpDriveLoop(&walk,feet,i%50 != 0));
    /* A detour can take us backwards or upstairs without turning
       the compass. Compare the projected bearings at the same origin. */
    const float north[] = {0,768,0}, here[] = {-176,-2192,100};
    CHECK(!SpDriveTurn(north,here,(float[]){-176,-1424,100}));
    CHECK(!SpDriveTurn(north,here,(float[]){-376,-1451,100}));
    CHECK(SpDriveTurn(north,here,(float[]){592,-2192,100}));
    CHECK(SpDriveTurn(north,here,(float[]){-176,-2960,100}));
    CHECK(SpDriveAtNode(&graph,feet,mark,24,NULL));
    CHECK(!SpDriveAtNode(&graph,mark,feet,24,NULL));
    CHECK(!SpDriveAtNode(&graph,feet,mark,24,&(NavLink){.ladder=1}));
    CHECK(!SpDriveAtNode(&graph,feet,mark,24,&(NavLink){.wallHop=1}));
    blocked = 1;
    CHECK(!SpDriveAtNode(&graph,feet,mark,24,NULL));
    blocked = 0;
    mark[0] = 50;
    CHECK(!SpDriveAtNode(&graph,feet,mark,24,NULL));
    /* This bearing differs by one float step with the Mac single-precision routine. */
    CHECK(SpDriveAngle(71,6) == 0x1.54ada8p+6f);
    CHECK(SpDriveAngle(-71,6) == -0x1.54ada8p+6f);
    CHECK(SpDriveMarker(0,0) == -1);
    CHECK(SpDriveMarker(8,3) == 3);
    CHECK(SpDriveMarker(9,0) == 0);
    CHECK(SpDriveMarker(9,1) == 3);
    CHECK(SpDriveMarker(9,2) == 0);
    CHECK(SpDriveMarker(8 | (1u<<31),1) == 31);
    CHECK(SpDriveRange((float[]){0,1,.001f},2000) > 1600);
    CHECK(SpDriveRange((float[]){0,1,.001f},900) == 900);
    CHECK(SpDriveRange((float[]){10,500,1},900) == 500);
    float sample[3], origin[] = {20,30,40}, left[] = {0,1,0};
    CHECK(SpDriveSample(origin,left,9,0,0,sample) && sample[2] == -12);
    CHECK(!SpDriveSample(origin,left,10,0,0,sample));
    CHECK(SpDriveSample(origin,left,12,1,0,sample) && sample[1] == 22 && sample[2] == 86);
    CHECK(SpDriveSample(origin,left,13,1,0,sample) && sample[1] == 38 && sample[2] == 86);
    CHECK(!SpDriveSample(origin,left,20,1,0,sample));
    CHECK(SpDriveSample(origin,left,0,0,48,sample) && sample[1] == 30 && sample[2] == 88);
    CHECK(SpDriveSample(origin,left,1,0,48,sample) && sample[2] == 101);
    CHECK(!SpDriveSample(origin,left,21,1,48,sample));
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
    /* A held trigger must still count toward the long-burst sidestep.
       Release between shots only for guns that require a fresh press. */
    for (int automatic = 0; automatic <= 1; ++automatic) {
        SpTactics burst = {0};
        SpObservation target = o;
        target.automatic = automatic;
        for (int i = 0; i < 32; ++i) {
            SpControls shot = {0};
            ++target.tick;
            SpReact(&burst,&target,&shot);
            CHECK(!!strchr(shot.keys,'f') == (automatic || i%3 != 2));
        }
        CHECK(SpReposition(&burst,&target));
        target.seen = 0;
        SpControls stop = {0};
        SpReact(&burst,&target,&stop);
        CHECK(!strchr(stop.keys,'f') && !burst.fire);
    }
    /* A soldier still visible at the same bearing after three rounds
       can be behind low cover. Move the firing position before retrying. */
    SpTactics firing = t;
    SpObservation sight = o;
    for (int i = 1; i <= 3; ++i) {
        sight.tick += 32;
        sight.clip--;
        c = (SpControls){0,45,"w"};
        SpReact(&firing,&sight,&c);
        CHECK(!!strpbrk(c.keys,"ad") == (i == 3));
    }
    sight.tick++;
    sight.warning = 1;
    SpReact(&firing,&sight,&c);
    CHECK(!strpbrk(c.keys,"ad"));
    firing = t;
    sight = o;
    for (int i = 0; i < 6; ++i) {
        sight.tick += 32;
        sight.clip--;
        sight.aimYaw += 10;
        c = (SpControls){0,45,"w"};
        SpReact(&firing,&sight,&c);
        CHECK(!strpbrk(c.keys,"ad"));
    }
    c = (SpControls){0,12,"z"};
    SpReact(&t,&o,&c);
    CHECK(!strcmp(c.keys,"zhf"));
    /* A prone turn may take many commands. Keep aiming, without
       sending a round through the intervening field of view. */
    SpTactics turn = {.walk=90};
    SpObservation low = o;
    low.warning = low.prone = 1;
    low.yaw = -32;
    low.aimYaw = 6;
    SpReact(&turn,&low,&c);
    CHECK(!strchr(c.keys,'f') && strchr(c.keys,'h') && c.yaw == 6);
    low.yaw = 179;
    low.aimYaw = -179;
    ++low.tick;
    SpReact(&turn,&low,&c);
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
    c = (SpControls){0,45,"w"};
    SpReact(&t,&o,&c);
    CHECK(!strcmp(c.keys,"w"));
    o.canTopUp = 1;
    SpReact(&t,&o,&c);
    CHECK(!strcmp(c.keys,"cr"));
    o.canTopUp = 0;
    o.warning = 1;
    o.clip = 0;
    SpReact(&t,&o,&c);
    CHECK(!strcmp(c.keys,"scr"));
    o.warning = 0;
    o.tick += 10;
    SpReact(&t,&o,&c);
    CHECK(!strcmp(c.keys,"zr") && c.yaw == o.yaw+8);
    o.reserve = 0;
    o.swap = 2;
    SpReact(&t,&o,&c);
    CHECK(!strcmp(c.keys,"z2"));
    o.swap = 0;
    o.tick += 5;
    SpTactics trench = {0};
    SpObservation resting = {.tick=80,.use=1};
    c = (SpControls){0,45,"z"};
    SpReact(&trench,&resting,&c);
    CHECK(!strcmp(c.keys,"ez"));
    resting.use = 0;
    resting.prone = resting.armed = resting.reserve = 1;
    c = (SpControls){0,45,"w"};
    SpReact(&trench,&resting,&c);
    CHECK(!strcmp(c.keys,"zr"));
    resting.reloading = 1;
    SpReact(&trench,&resting,&c);
    CHECK(!strcmp(c.keys,"z"));
    c = (SpControls){0,45,""};
    o.use = o.plant = 1;
    SpReact(&t,&o,&c);
    CHECK(!strcmp(c.keys,"e"));
    ++o.tick;
    SpReact(&t,&o,&c);
    CHECK(!strcmp(c.keys,"s"));
    o.reply = 'n';
    SpReact(&t,&o,&c);
    CHECK(!strcmp(c.keys,"n"));
    CHECK(SpDriveArmor("xmodel/vehicle_panzer_ii"));
    CHECK(SpDriveSurrender("soldier_surrendering_loop"));
    CHECK(SpDriveSurrender("SURRENDER_dialogue"));
    CHECK(!SpDriveSurrender("soldier_stand_aim") && !SpDriveSurrender(NULL));
    CHECK(SpDriveArmor("xmodel/german_artillery_flak88"));
    CHECK(!SpDriveArmor(NULL) && !SpDriveArmor("xmodel/vehicle_crusader2"));
    CHECK(!SpDriveArmor("xmodel/vehicle_panzer_ii_destroyed"));
    /* The Libya column can cross the sight between the player and a Panzer.
       The gun is below the sight, so leave room under the line too. */
    const float tankEye[] = {0,0,80}, distant[] = {4000,0,480};
    CHECK(SpDriveScreened(tankEye,distant,(float[]){2000,0,244}));
    CHECK(SpDriveScreened(tankEye,distant,(float[]){2000,50,184}));
    CHECK(!SpDriveScreened(tankEye,distant,(float[]){2000,120,244}));
    CHECK(!SpDriveScreened(tankEye,distant,(float[]){2000,0,0}));
    CHECK(!SpDriveScreened(tankEye,distant,(float[]){4250,0,469}));
    CHECK(!SpDriveScreened(tankEye,distant,(float[]){-250,0,19}));
    CHECK(!SpDriveScreened(tankEye,tankEye,(float[]){0,0,80}));
    /* Looking off to the side must not throw away steering or braking. */
    o = (SpObservation){.tick=110,.armed=1,.driving=1,.seen=1,.aimPitch=5,.aimYaw=63,.clip=1};
    t = (SpTactics){0};
    c = (SpControls){0,12,"wd"};
    SpReact(&t,&o,&c);
    CHECK(!strcmp(c.keys,"wdhf") && c.yaw == 63 && c.pitch == 5);
    c = (SpControls){0,12,"s"};
    SpReact(&t,&o,&c);
    CHECK(!strcmp(c.keys,"shf"));
    /* A stationary target beyond a ridge can be visible above the
       muzzle. Try a higher aim, then move. Reset on a new bearing. */
    SpTactics ridge = {0};
    SpObservation armor = o;
    armor.armorRange = 620;
    armor.aimPitch = 7.4f;
    for (int i = 0; i <= 192; ++i) {
        armor.tick++;
        c = (SpControls){0,12,"wa"};
        SpReact(&ridge,&armor,&c);
        if (i == 0) CHECK(c.pitch == armor.aimPitch && !strchr(c.keys,'w'));
        if (i == 80) CHECK(c.pitch < 6 && c.pitch > 4);
        if (i == 144) CHECK(c.pitch < 4);
        if (i == 192) CHECK(!strncmp(c.keys,"wa",2));
    }
    armor.aimYaw += 20;
    c = (SpControls){0,12,"wa"};
    SpReact(&ridge,&armor,&c);
    CHECK(c.pitch == armor.aimPitch && !strchr(c.keys,'w'));
    /* The requested bearing can change while the turret is still
       sweeping across a friendly tank in the Libya column. */
    SpObservation crossing = o;
    crossing.armorRange = 6400;
    crossing.aimYaw = 3.2f;
    crossing.aimPitch = -5.5f;
    crossing.barrelYaw = 337.9f;
    crossing.barrelPitch = 0;
    SpTactics sweep = {0};
    c = (SpControls){0,12,"wd"};
    SpReact(&sweep,&crossing,&c);
    CHECK(!strcmp(c.keys,"wdh") && c.yaw == crossing.aimYaw);
    CHECK(c.pitch < -5.7f && c.pitch > -6);
    crossing.barrelYaw = 363.2f;
    c = (SpControls){0,12,"wd"};
    SpReact(&sweep,&crossing,&c);
    CHECK(!strchr(c.keys,'f'));
    crossing.barrelPitch = 360+c.pitch;
    c = (SpControls){0,12,"wd"};
    SpReact(&sweep,&crossing,&c);
    CHECK(!strcmp(c.keys,"wdhf"));
    o.barrelYaw = o.aimYaw;
    o.barrelPitch = o.aimPitch;
    o.armorRange = 880;
    c = (SpControls){0,12,"wa"};
    SpReact(&t,&o,&c);
    CHECK(!strcmp(c.keys,"h"));
    o.armorRange = 380;
    c = (SpControls){0,12,"w"};
    SpReact(&t,&o,&c);
    CHECK(!strcmp(c.keys,"shf"));
    o.seen = 0;
    c = (SpControls){0,12,"wa"};
    SpReact(&t,&o,&c);
    CHECK(!strcmp(c.keys,"wa"));
    /* Prone is not a way to get the tank out of incoming fire. */
    o.warning = o.mounted = 1;
    t.cover = o.tick + 5;
    c = (SpControls){0,12,"wd"};
    SpReact(&t,&o,&c);
    CHECK(!strcmp(c.keys,"wd") && !t.cover && c.yaw == 12);
    /* The same warning should not cancel a shot from a fixed mount. */
    o.driving = 0;
    t.cover = o.tick + 5;
    c = (SpControls){-19,75,"f"};
    SpReact(&t,&o,&c);
    CHECK(!strcmp(c.keys,"f") && !t.cover && c.yaw == 75 && c.pitch == -19);
    SpDetour pivot = {0};
    for (unsigned i = 1; i <= 30; ++i) {
        c = (SpControls){0,-150,""};
        SpDriveTank(&pivot,i,0,(float)i,&c);
        CHECK(!pivot.began);
        pivot.turning = 1;
    }
    for (unsigned i = 31; i <= 44; ++i) {
        c = (SpControls){0,-150,""};
        SpDriveTank(&pivot,i,0,30,&c);
    }
    CHECK(pivot.began == 44 && !strcmp(c.keys,"s"));
    /* Holding a stationary shot cancels the planned steering input. */
    pivot = (SpDetour){0};
    for (unsigned i = 1; i <= 30; ++i) {
        c = (SpControls){0,-150,""};
        SpDriveTank(&pivot,i,0,30,&c);
        CHECK(!pivot.began);
    }
    SpDetour d = {0};
    c = (SpControls){0,-175,""};
    SpDriveTank(&d,10,0,175,&c);
    CHECK(!strcmp(c.keys,"wa"));
    SpDriveTank(&d,11,0,-85,&c);
    CHECK(!strcmp(c.keys,"d"));
    SpDriveTank(&d,25,14,-175,&c);
    CHECK(!strcmp(c.keys,"s"));
    SpDriveTank(&d,47,0,-175,&c);
    CHECK(!strcmp(c.keys,"d"));
    SpDriveTank(&d,71,0,-175,&c);
    CHECK(!strcmp(c.keys,"w"));
    SpDriveTank(&d,113,0,-175,&c);
    CHECK(!d.began && !strcmp(c.keys,"w"));
    SpDriveTank(&d,127,14,-175,&c);
    SpDriveTank(&d,149,0,-175,&c);
    CHECK(!strcmp(c.keys,"a"));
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
    /* A slow prone turn still makes progress. Stay below the lip
       until the damage warning clears, even across the yaw wrap. */
    for (int warning = 0; warning <= 1; ++warning) {
        t = (SpTactics){0};
        o = (SpObservation){.tick=40,.warning=1,.prone=1,.yaw=165};
        for (; o.tick <= 55; ++o.tick) {
            if (o.tick == 50) o.warning = warning;
            SpReact(&t,&o,&c);
            o.yaw += 2.75f;
            if (o.yaw >= 180) o.yaw -= 360;
        }
        CHECK(!strcmp(c.keys,warning ? "z" : "c"));
    }
    t = (SpTactics){0};
    o.tick = 40;
    o.yaw = 135;
    for (; o.tick <= 55; ++o.tick) {
        SpReact(&t,&o,&c);
        o.yaw += 8;
        if (o.yaw >= 180) o.yaw -= 360;
    }
    CHECK(!strcmp(c.keys,"z"));
    return 0;
}
