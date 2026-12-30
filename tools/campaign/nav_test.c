#include "nav.h"
#undef NDEBUG
#include <assert.h>
#include <string.h>

int main(void)
{
    SpHost h = {0};
    SpRecord records[8] = {0};
    SpWorld w;
    Nav g;
    unsigned char header[340] = "IBSP\4";
    assert(NavHeader(header, sizeof(header)));
    header[312] = 20;
    header[316] = 64;
    header[317] = 1;
    assert(NavHeader(header, sizeof(header)) && !NavHeader(header, sizeof(header)-1));
    header[8] = 2;
    header[12] = 63;
    header[13] = 1;
    assert(!NavHeader(header, sizeof(header)));
    assert(SpBegin(&h, 8, 1) && SpSpawn(&h));
    assert(SpPrepare(&w, &h, records, ""));
    assert(!NavLoad(&g, &w, NULL, 0) && !g.count);
    const char map[] =
        "{\"classname\" \"node_pathnode\" \"origin\" \"0 0 0\"}"
        "{\"classname\" \"node_cover_prone\" \"origin\" \"1 0 0\" \"script_team\" \"axis\"}"
        "{\"classname\" \"node_cover_left\" \"origin\" \"2 0 0\" \"spawnflags\" \"4\"}";
    assert(SpParse(&h, records, map, sizeof(map)));
    unsigned char data[] = {8,0,0,0,3,0, 2,0,1,0,0,0,128,63,2,0,0,0,0,64,
                            0,0,0,0,254,63,254,1};
    size_t size = sizeof(data)-2;
    for (size_t n = 0; n < size; n++)
        assert(NavLoad(&g, &w, data, n));
    assert(!NavLoad(&g, &w, data, size));
    assert(g.count == 3 && g.edges == 2 && g.nodes[1].teams == NAV_AXIS);
    assert(g.nodes[1].stance == NAV_PRONE && g.nodes[2].flags == 4 && g.nodes[2].cover);
    assert(g.links[1].cost == 2 && g.pairBytes == 1 && g.pairs[0] == 63);
    assert(NavLoad(&g, &w, data, sizeof(data)));
    const unsigned bad[][2] = {{0,7},{4,4},{6,3},{8,0},{8,3},{14,1},{13,127},{13,191},
                               {24,0},{24,1},{24,253},{24,255}};
    for (unsigned i = 0; i < sizeof(bad)/sizeof(*bad); ++i) {
        unsigned char copy[sizeof(data)];
        memcpy(copy, data, size);
        copy[bad[i][0]] = bad[i][1];
        assert(NavLoad(&g, &w, copy, size) && !g.nodes);
    }
    records[1].fields[1].value = "0 nan 0";
    assert(NavLoad(&g, &w, data, size));
    SpEnd(&h);

    const char ladder[] =
        "{\"classname\" \"node_negotiation_begin\" \"origin\" \"0 0 120\" \"animscript\" \"ladder_down\" \"target\" \"base\"}"
        "{\"classname\" \"node_negotiation_end\" \"origin\" \"40 0 0\" \"targetname\" \"base\"}"
        "{\"classname\" \"node_negotiation_end\" \"origin\" \"40 8 0\" \"targetname\" \"other\"}";
    memset(records,0,sizeof(records));
    assert(SpBegin(&h,8,1) && SpSpawn(&h) && SpParse(&h,records,ladder,sizeof(ladder)));
    assert(SpPrepare(&w,&h,records,"") && !NavLoad(&g,&w,data,size));
    assert(g.links[0].ladder && !g.links[1].ladder);
    records[1].fields[2].value = "crouch_jump_down_40";
    records[1].fields[1].value = "0 0 84";
    assert(!NavLoad(&g,&w,data,size));
    assert(g.links[0].ledge == NAV_CROUCH_JUMP && NavArcSteps(&g.links[0]) == 19 && !g.links[1].ledge);
    records[1].fields[2].value = "jump_down_96";
    records[1].fields[1].value = "0 0 101";
    assert(!NavLoad(&g,&w,data,size));
    assert(g.links[0].ledge == NAV_HIGH_DROP && NavArcSteps(&g.links[0]) == 21 && !g.links[1].ledge);
    records[1].fields[1].value = "0 0 -12";
    assert(!NavLoad(&g,&w,data,size) && !g.links[0].ledge);
    records[1].fields[2].value = "crouch_jump_down_40";
    assert(!NavLoad(&g,&w,data,size) && !g.links[0].ledge);
    records[1].fields[1].value = "0 0 120";
    records[1].fields[2].value = "step_down";
    assert(!NavLoad(&g,&w,data,size));
    assert(g.links[0].ledge == NAV_STEP_DOWN && !g.links[1].ledge);
    records[1].fields[2].value = "step_up";
    assert(!NavLoad(&g,&w,data,size) && !g.links[0].ledge);
    records[1].fields[1].value = "0 0 -32";
    assert(!NavLoad(&g,&w,data,size));
    assert(g.links[0].ledge == NAV_STEP_UP && !g.links[1].ledge);
    records[1].fields[2].value = "ladder_down";
    records[1].fields[1].value = "0 0 0";
    assert(!NavLoad(&g,&w,data,size) && !g.links[0].ladder);
    records[1].fields[1].value = "0 0 -144";
    records[1].fields[2].value = "ladder_up";
    records[1].fields[3].key = "script_linkTo";
    assert(!NavLoad(&g,&w,data,size) && !g.links[0].ladder);
    records[2].fields[2].key = "script_linkName";
    assert(!NavLoad(&g,&w,data,size) && g.links[0].ladder && !g.links[1].ladder);
    SpEnd(&h);

    const char wall[] =
        "{\"classname\" \"node_negotiation_begin\" \"origin\" \"0 0 0\""
        " \"animscript\" \"jump_over_high_wall\" \"target\" \"far\"}"
        "{\"classname\" \"node_negotiation_end\" \"origin\" \"60 0 0\" \"targetname\" \"far\"}"
        "{\"classname\" \"node_negotiation_end\" \"origin\" \"0 60 0\" \"targetname\" \"other\"}";
    memset(records,0,sizeof(records));
    assert(SpBegin(&h,8,1) && SpSpawn(&h) && SpParse(&h,records,wall,sizeof(wall)));
    assert(SpPrepare(&w,&h,records,"") && !NavLoad(&g,&w,data,size));
    assert(g.links[0].wallHop && !g.links[1].wallHop);
    SpEnd(&h);
}
