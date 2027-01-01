/* Recognize the campaign's finite menu vocabulary. Actions are inspected
   as strings here and are never forwarded to the console. */
#include "choices.h"
#include "menu_read.h"
#include "records.h"
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

typedef struct {
    SpChoices *menu;
    const SpStages *stages;
    unsigned required, count, page;
    const char *prompt;
    int promptIndex;
} Reader;

static int Label(char dst[SP_LABEL], const char *label)
{
    if (label[0] != '@' || !SpTokenValid(label+1, SP_LABEL-2, "")) return 0;
    strcpy(dst, label);
    return 1;
}

static int Difficulty(const char *action)
{
    static const char *const names[] = {"easy", "medium", "hard", "fu"};
    int skill = -1;
    for (int i = 0; i < 4; ++i) {
        char command[64];
        snprintf(command, sizeof(command), "\"exec\" \"difficulty%s\"", names[i]);
        const char *p = strstr(action, command);
        if (!p) continue;
        if (skill != -1 || strstr(p+1, command)) return -2;
        skill = i;
    }
    return skill;
}

static int Prompt(Reader *r, const char *label, const char *action)
{
    const char *prefix = "\"scriptmenuresponse\" \"";
    const char *p = strstr(action, prefix);
    if (!p) return 1;
    char close[80];
    snprintf(close, sizeof(close), "\"close\" \"%s\"", r->prompt);
    if (!strstr(action, close) || strstr(p+1, prefix)) return 0;
    int toggle = strstr(action, "\"execnow\" \"toggle ui_mousepitch\"") != NULL;
    int skill = Difficulty(action);
    p += strlen(prefix);
    unsigned at, code;
    if (r->promptIndex == 3) {
        if (skill < 0 || toggle || strncmp(p, "choose_skill\"", 13)) return 0;
        at = 6 + skill;
        code = 5 + skill;
    } else {
        const char *keys[] = {"try_invert\"", "accept_normal\"", "yes\"", "no\""};
        unsigned i;
        for (i = 0; i < 4; ++i)
            if (!strncmp(p, keys[i], strlen(keys[i]))) break;
        if (i == 4 || (i >= 2) != (r->promptIndex == 2) || toggle != (i == 0) || skill != -1) return 0;
        if (!strncmp(label, "@MENU_", 6)) label += 6;
        if (strcasecmp(label, "yes") && strcasecmp(label, "no")) return 0;
        at = 2*r->promptIndex + !strcasecmp(label, "no");
        code = i + 1;
    }
    if (r->menu->prompts[at]) return 0;
    r->menu->prompts[at] = code;
    return 1;
}

static int Mission(Reader *r, const char *button, const char *label, const char *action)
{
    const char *prefix = "\"setdvar\" \"ui_selected_map\" \"map ";
    const char *p = strstr(action, prefix);
    if (!p || !strstr(action, "\"open\" \"popmenu_difficulty\"")) return 1;
    p += strlen(prefix);
    size_t n = strcspn(p, "\"");
    if (p[n] != '"' || r->count == SP_CHOICES) return 0;
    const SpStage *stages = r->stages->order.stages;
    unsigned i;
    for (i = 0; i < SP_VICTORY; ++i)
        if (r->stages->pages[i] == r->page && strlen(stages[i].name) == n &&
            !strncmp(stages[i].name, p, n)) break;
    if (i == SP_VICTORY) return 0;
    unsigned level = stages[i].level ? i : i+1;
    if (level >= SP_VICTORY || !stages[level].level || stages[level].level > 5) return 0;
    char key[24];
    snprintf(key, sizeof(key), "button%02u", stages[level].level);
    if (strcmp(button, key)) return 0;
    for (unsigned j = 0; j < r->count; ++j)
        if (r->menu->choices[j].level == level) return 0;
    SpChoice *choice = r->menu->choices + r->count++;
    choice->target = i;
    choice->level = level;
    return Label(choice->label, label);
}

static const struct { const char *menu, *key, *action; } required[] = {
    {"main_text", "resume", "\"open\" \"resume_popmenu\""},
    {"main_text", "newgame", NULL},
    {"main_text", "campaign", "\"open\" \"mission_select\""},
    {"main_text", "credit", "\"exec\" \"map credits\""},
    {"main_text", "quit", ""},
    {"main_text", "backtogame", "\"close\" \"main\""},
    {"main_text", "restart", "\"open\" \"restart_popmenu\""},
    {"restart_popmenu", "yes", "\"exec\" \"fast_restart\""},
    {"restart_popmenu", "no", ""},
    {"resume_popmenu", "yes", "\"exec\" \"loadgame_continue\""},
    {"popmenu_ingame_difficulty_warning", "yes", "fast_restart\""},
    {"popmenu_ingame_difficulty_warning", "yes", "\"open\" \"popmenu_difficulty\""},
    {"popmenu_ingame_difficulty_warning", "no", "\"close\" \"popmenu_ingame_difficulty_warning\""},
    {"victoryscreen", "continue", "\"nextlevel\""},
    {"victoryscreen", "next_mission", "\"nextlevel\""}
};
enum { REQUIREMENTS = sizeof(required)/sizeof(required[0]) };

static int Item(void *ctx, const char *menu, const char *button, const char *label,
                const char *command, int index)
{
    (void)index;
    Reader *r = ctx;
    if (!button) return 1;
    char action[2048];
    if (strlen(command) >= sizeof(action)) return 0;
    strcpy(action, command);
    SpLower(action);
    if (r->prompt) return strcasecmp(menu, r->prompt) || Prompt(r, label, action);
    if (r->page) {
        char name[32];
        snprintf(name, sizeof(name), "mission_select_%02u", r->page);
        return strcasecmp(menu, name) || Mission(r, button, label, action);
    }
    for (unsigned i = 0; i < REQUIREMENTS; ++i) {
        if (strcasecmp(menu, required[i].menu) || strcmp(button, required[i].key)) continue;
        char start[64];
        snprintf(start, sizeof(start), "map %s\"", r->stages->order.stages[0].name);
        if (!strstr(action, required[i].action ? required[i].action : start)) continue;
        if (i < 9 && !Label(r->menu->labels[i], label)) return 0;
        r->required |= 1u << i;
    }
    if (!strcasecmp(menu, "popmenu_difficulty")) {
        int skill = Difficulty(action);
        if (skill >= 0 && strstr(action, "\"exec\" \"vstr ui_selected_map\""))
            return Label(r->menu->labels[9+skill], label);
    }
    if (!strcasecmp(menu, "mission_select") && *label) {
        for (unsigned i = 0; i < SP_CHAPTERS; ++i) {
            char open[48];
            snprintf(open, sizeof(open), "\"open\" \"mission_select_%02u\"", i+1);
            if (!r->menu->labels[13+i][0] && strstr(action, open))
                return Label(r->menu->labels[13+i], label);
        }
    }
    return 1;
}

static int Artwork(SpChoices *menu, const SpStock *stock)
{
    const SpMember *m = SpFindMember(stock, "ui/mission_select/missiondefs.menu");
    if (!m) return 1;
    char *text = (char *)SpReadMember(m, SP_MIB);
    if (!text) return 0;
    char *line = text;
    while (line) {
        char *next = strchr(line, '\n');
        if (next) *next++ = 0;
        char key[64], value[68];
        if (sscanf(line, " #define %63s %67s", key, value) == 2) {
            char *name = value;
            size_t n = strlen(name);
            if (n >= 2 && *name == '"' && name[n-1] == '"') {
                name[n-1] = 0;
                ++name;
            }
            SpLower(name);
            char path[80];
            snprintf(path, sizeof(path), "materials/%s", name);
            if (SpTokenValid(name, 63, "") && SpFindMember(stock, path)) {
                const char *suffix[] = {"BACKGROUND_TOP", "BACKGROUND_BOTTOM", "IMAGE"};
                for (unsigned i = 0; i < SP_CHAPTERS; ++i)
                    for (unsigned j = 0; j < 8; ++j) {
                        char match[64];
                        if (j < 3) snprintf(match, sizeof(match), "MISSION_%02u_%s", i+1, suffix[j]);
                        else snprintf(match, sizeof(match), "MISSION_%02u_LEVEL_%02u_IMAGE", i+1, j-2);
                        if (!strcmp(key, match)) strcpy(menu->art[i][j], name);
                    }
            }
        }
        line = next;
    }
    free(text);
    return 1;
}

int SpReadChoices(SpChoices *menu, const SpStock *stock, const SpStages *stages)
{
    *menu = (SpChoices){0};
    Reader r = {.menu = menu, .stages = stages};
    const char *roots[] = {"ui/main.menu", "ui/victoryscreen.menu", "ui/difficulty.menu",
                           "ui/mission_select/mission_select.menu"};
    for (unsigned i = 0; i < 4; ++i)
        if (!SpReadMenu(stock, roots[i], Item, &r)) return 0;
    if (r.required != (1u << REQUIREMENTS)-1) return 0;
    for (unsigned i = 0; i < SP_LABELS; ++i)
        if (!menu->labels[i][0]) return 0;
    char path[80];
    for (r.page = 1; r.page <= SP_CHAPTERS; ++r.page) {
        snprintf(path, sizeof(path), "ui/mission_select/mission_select_%02u.menu", r.page);
        if (!SpReadMenu(stock, path, Item, &r)) return 0;
    }
    if (r.count != SP_CHOICES) return 0;
    const char *prompts[] = {"invert_axis1", "invert_axis2", "moscow_skill", "moscow_difficulty"};
    for (int i = 0; i < 4; ++i) {
        r.prompt = prompts[i];
        r.promptIndex = i;
        snprintf(path, sizeof(path), "ui/scriptmenus/%s.menu", r.prompt);
        if (!SpReadMenu(stock, path, Item, &r)) return 0;
    }
    return !memchr(menu->prompts, 0, sizeof(menu->prompts)) && Artwork(menu, stock);
}

int SpButton(const SpChoices *menu, int stage, int includeBriefing)
{
    for (int i = 0; i < SP_CHOICES; ++i)
        if (menu->choices[i].level == (unsigned)stage ||
            (includeBriefing && menu->choices[i].target == (unsigned)stage)) return i;
    return -1;
}

void SpSettings(unsigned char *out, const SpStages *stages, const SpProgress *p, const SpChoices *menu)
{
    unsigned char best[SP_CHAPTERS];
    memset(best, 5, sizeof(best));
    memset(out, 0, SP_CHAPTERS);
    memset(out + SP_CHAPTERS, '0', 5*SP_CHAPTERS);
    for (unsigned i = 0; i < SP_VICTORY; ++i) {
        unsigned level = stages->order.stages[i].level, page = stages->pages[i]-1;
        if (!level) continue;
        out[SP_CHAPTERS + 5*page + level-1] += p->best[i];
        if (SpUnlocked(&stages->order, p, i)) out[page] = level;
        if (best[page] > p->best[i]) best[page] = p->best[i];
    }
    for (unsigned i = 0; i < SP_CHAPTERS; ++i)
        if (best[i] && best[i] <= 4) out[i] = best[i]+9;
    memcpy(out + 6*SP_CHAPTERS, menu->prompts, sizeof(menu->prompts));
}

void SpMenuRows(SpBuffer *out, const SpStages *stages, const SpProgress *p,
                const SpChoices *menu, int present)
{
    SpFormat(out, "%d %u %d\n", present && !p->finished, p->skill, SP_CHOICES);
    for (int i = 0; i < SP_LABELS; ++i) SpFormat(out, "%s\n", menu->labels[i]+1);
    for (int i = 0; i < SP_CHAPTERS; ++i)
        for (int j = 0; j < 3; ++j)
            SpFormat(out, "%s%c", *menu->art[i][j] ? menu->art[i][j] : "-", j == 2 ? '\n' : ' ');
    for (int i = 0; i < SP_CHOICES; ++i) {
        const SpChoice *c = menu->choices+i;
        unsigned page = stages->pages[c->target];
        const char *art = menu->art[page-1][2 + stages->order.stages[c->level].level];
        if (!*art) art = menu->art[page-1][2];
        SpFormat(out, "%u %d %s %s\n", page, SpUnlocked(&stages->order, p, c->target),
                 c->label+1, *art ? art : "-");
    }
}
