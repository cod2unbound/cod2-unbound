#ifndef CAMPAIGN_CONTROLS_H
#define CAMPAIGN_CONTROLS_H
#include <strings.h>

/* Both the script arrays and inline localized hints describe the same
   local SDL keys. No user profile is loaded in the campaign host. */
static inline const char *SpBinding(const char *action)
{
    static const char *names[][2] = {
        {"+moveup","SPACE"}, {"+gostand","SPACE"}, {"+prone","Z"}, {"+movedown","C"},
        {"+melee","B"}, {"+attack","MOUSE1"}, {"+speed_throw","MOUSE2"}, {"+reload","R"},
        {"+activate","E"}, {"+use","E"}, {"+frag","G"}, {"+smoke","Q"},
        {"weapnext","MWHEELDOWN"}, {"weapprev","MWHEELUP"}, {"+speed","MOUSE2"},
        {"+forward","W"}, {"+back","S"}, {"+moveleft","A"}, {"+moveright","D"},
        {"+leanleft","V"}, {"+leanright","F"}, {"+scores","TAB"}, {"+smokegrenade","Q"}, {"+fraggrenade","G"},
        {"gocrouch","C"}, {"goprone","Z"}, {NULL}
    };
    for (unsigned i = 0; names[i][0]; ++i)
        if (!strcasecmp(action,names[i][0])) return names[i][1];
    return NULL;
}
#endif
