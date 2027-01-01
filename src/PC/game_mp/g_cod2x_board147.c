#if defined(COD2_CODX_147) && COD2_CODX_147
#include "common_types.h"
#include "imports.h"
#include "PC/qcommon/cod2x_fields147.h"
#include "PC/server_mp/cod2x_server.h"
#include <math.h>
#include <stdlib.h>

extern level_locals_t level;
extern unsigned int AllocObject(void);
extern unsigned int FindVariable(unsigned int object, unsigned int name);
extern unsigned int SL_FindString(const char *);
extern const char *SL_ConvertToString(unsigned int name);
extern int GetVarType(unsigned int id);
extern VariableUnion *GetVariableValueAddress(unsigned int id);
extern void RemoveRefToObject(unsigned int id);
extern void Scr_AddObject(unsigned int id);
extern unsigned int Scr_GetNumParam(void);
extern int Scr_GetType(unsigned int index);
extern const char *Scr_GetString(unsigned int index);
extern const char *Scr_GetIString(unsigned int index);
extern int Scr_GetInt(unsigned index);
extern gentity_t *Scr_GetEntity(unsigned index);
extern float Scr_GetFloat(unsigned int index);
extern void Scr_GetVector(unsigned int index, float *out);
extern void Scr_ParamError(unsigned int index, const char *message);
extern void Scr_Error(const char *message);
extern void Com_Printf(const char *fmt, ...);
extern int I_stricmp(const char *, const char *);

/* Only canonical field numbers survive compilation. Keep just the names
   understood by this module, without retaining any compiler-owned objects. */
static const char *const fieldNames[] = {
    "heading", "icon", "color", "score", "order", "showempty", "group", "solo", "seesall",
    "text", "who", "state", "width", "align", "headingrow", "headingsize", "size", "cell",
    "margin", "showtab", "showmenu", "showintermission", "line", "auto", "style", "length",
    "alpha", "visibility", "autohide", "headingfontsize", "fontsize", "team"
};
static unsigned short fieldNumbers[sizeof(fieldNames)/sizeof(*fieldNames)];

void G_Cod2xBoardFields(const unsigned short *table)
{
    for (unsigned i = 0; i < sizeof(fieldNames)/sizeof(*fieldNames); ++i) {
        unsigned name = table ? SL_FindString(fieldNames[i]) : 0;
        fieldNumbers[i] = name && name < 65536 ? table[name] : 0;
    }
}

static VariableValue BoardField(unsigned object, const char *name)
{
    VariableValue result = {0};
    if (!object)
        return result;
    for (unsigned i = 0; i < sizeof(fieldNames)/sizeof(*fieldNames); ++i) {
        if (!fieldNumbers[i] || strcmp(fieldNames[i], name))
            continue;
        unsigned field = FindVariable(object, fieldNumbers[i]);
        if (field) {
            result.type = GetVarType(field);
            result.u = *GetVariableValueAddress(field);
        }
        break;
    }
    return result;
}

static void BoardKeep(unsigned *object)
{
    if (!*object)
        *object = AllocObject();
    Scr_AddObject(*object);
}

static void BoardRelease(unsigned *object)
{
    if (*object)
        RemoveRefToObject(*object);
    *object = 0;
}

static void BoardText(VariableValue v, char *out, size_t cap)
{
    switch (v.type) {
    case 2: case 3:
        snprintf(out, cap, "%s%s", v.type == 3 ? "\x14" : "", SL_ConvertToString(v.u.stringValue));
        break;
    case 5: snprintf(out, cap, "%.1f", v.u.floatValue); break;
    case 6: snprintf(out, cap, "%d", v.u.intValue); break;
    default: *out = 0; break;
    }
}

static double BoardNumber(VariableValue v, double fallback)
{
    if (v.type == 6)
        return v.u.intValue;
    if (v.type == 5 && isfinite(v.u.floatValue))
        return v.u.floatValue;
    if (v.type == 2) {
        const char *text = SL_ConvertToString(v.u.stringValue);
        char *end;
        double result = strtod(text, &end);
        if (end != text && !*end && isfinite(result))
            return result;
    }
    return fallback;
}

static int BoardInt(unsigned object, const char *name, int fallback)
{
    double n = BoardNumber(BoardField(object, name), fallback);
    return (int)fmax(-1000000000., fmin(n, 1000000000.));
}

static int BoardFlag(unsigned object, const char *name, int fallback)
{
    return BoardNumber(BoardField(object, name), fallback) != 0;
}

static void BoardRGB(char out[7], const float *rgb)
{
    static const char digits[] = "0123456789abcdef";
    for (int i = 0; i < 3; ++i) {
        int value = (int)(.5 + 255*fmax(0., fmin(1., rgb[i])));
        out[2*i] = digits[value >> 4];
        out[2*i+1] = digits[value & 15];
    }
    out[6] = 0;
}

static void BoardLower(char *name)
{
    for (; *name; ++name)
        if (*name >= 'A' && *name <= 'Z')
            *name += 'a'-'A';
}

static int BoardIdentifier(unsigned param, char out[64])
{
    const char *s = Scr_GetString(param);
    if (!*s || strlen(s) >= 64 || s[strspn(s, "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_")]) {
        Scr_ParamError(param, "Use a name with letters, digits and underscores.");
        return 0;
    }
    strcpy(out, s);
    BoardLower(out);
    return 1;
}

static int BoardPlayer(int slot)
{
    return (unsigned)slot < 64 && slot < level.maxclients && level.clients && level.clients[slot].sess.connected;
}

static int BoardArgType(unsigned index)
{
    return index < Scr_GetNumParam() ? Scr_GetType(index) : 0;
}

#include "g_cod2x_teams147.inc"
#include "g_cod2x_context147.inc"
#include "g_cod2x_score147.inc"
#include "g_cod2x_rows147.inc"

void G_Cod2xBoardFrame(void)
{
    BoardTeamsFrame();
    ActionFrame();
    ScoreFrame();
}

void G_Cod2xBoardLeave(int slot)
{
    if ((unsigned)slot >= 64)
        return;
    ActionLeave(slot);
    memset(scores.row+slot,0,sizeof(ScoreRow));
    boardRelations[slot] = 0;
    /* A departed teammate should not force an immediate rebuild through BoardTeamsFrame. */
    for (int i = 0; i < 64; ++i)
        boardRelations[i] &= ~(1ULL << slot);
    G_Cod2xBoardSoon();
    boardPlayerTeam[slot] = 0;
}

void G_Cod2xBoardShutdown(int complete)
{
    ActionClear(NULL);
    TeamsReset();
    ScoreReset();
    if (complete)
        memset(&rounds,0,sizeof(rounds));
}

BuiltinFunction G_Cod2xBoardFunction(const char **name, int *type)
{
    static const struct { const char *name; void (*call)(void); } registry[] = {
        {"scoreboardReset", ScoreReset},
        {"scoreboardAddColumnText", ScoreText},
        {"scoreboardAddColumnIcon", ScoreIcon},
        {"scoreboardAddColumnNick", ScoreNick},
        {"scoreboardAddColumnPing", ScorePing},
        {"scoreboardAddBackground", ScoreLayer},
        {"scoreboardSetSort", ScoreSort},
        {"scoreboardSetTeamOrder", ScoreOrder},
        {"scoreboardSetWidth", ScoreWidth},
        {"scoreboardSetFontSize", ScoreFont},
        {"scoreboardSetFooter", ScoreSetFooter},
        {"scoreboardSetContextMenu", ScoreMenu},
        {"scoreboardAddRow", ScoreAddRow},
        {"scoreboardSetRowValue", ScoreRowValue},
        {"scoreboardSetRowBackground", ScoreRowColor},
        {"scoreboardRemoveRow", ScoreRemoveRow},
        {"scoreboardShowProgress", ScoreShowProgress},
        {"scoreboardAddProgress", ScoreProgress},
        {"scoreboardClearProgress", ScoreClearProgress},
        {"scoreboardSaveSnapshot", ScoreSave},
        {"scoreboardRemoveSnapshots", G_Cod2xScoreHistoryClear},
        {"contextMenuReset", ContextReset}, {"contextMenuAddItem", ContextAdd},
        {"teamsReset", TeamsReset}, {"teamsAdd", TeamsAdd}, {"teamsGet", TeamsGet}, {"teamsRemove", TeamsRemove}
    };
    if (!scores.tab)
        ScoreReset();
    for (unsigned i = 0; i < sizeof(registry)/sizeof(*registry); ++i)
        if (!I_stricmp(*name, registry[i].name)) {
            *name = registry[i].name;
            *type = 0;
            return (BuiltinFunction)registry[i].call;
        }
    return NULL;
}
#endif
