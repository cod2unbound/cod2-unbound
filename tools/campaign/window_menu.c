/* Localized labels and availability come from the stock archive parser
   and validated profile. No command strings enter this event loop. */
#include "probe.h"
#include "location.h"
#include "window_menu.h"
#include "progress.h"
#include "window_controls.h"
#include <SDL_events.h>
#include <SDL_timer.h>
#include <time.h>

extern SDL_Window *sdl_gl_window;
extern refexport_t re;
extern const dvar_t *cl_paused;
extern void Dvar_SetInt(const dvar_t *, int), SND_Update(void);
extern void R_ScreenshotCommand(GfxScreenshotType);
extern int R_HasPendingScreenshot(void);

enum { RESUME, NEW_GAME, LIST, CREDITS, QUIT, BACK_TO_GAME, RESTART, YES, NO,
       SKILL, CHAPTER = SKILL + 4, LABELS = CHAPTER + 10 };
enum { HOME, CHAPTERS, LEVELS, DIFFICULTY, CONFIRM_RESUME, PAUSE, CONFIRM_RESTART, FAILED, CONFIRM_CHANGE,
       OPTIONS, CONTROLS, CAPTURE_KEY, SWAP_KEYS, RESET_KEYS, LOAD_LIST, SAVE_LIST,
       CONFIRM_LOAD, CONFIRM_SAVE, SAVE_RESULT, LOAD_ERROR, CONFIRM_MISSION, DETAIL, DETAIL_CHANGED };
enum { BACK = -1, RETURN_TO_MENU = -2, RETRY = -3, CHANGE = -4, EDIT_OPTIONS = -5,
       EDIT_KEYS = -6, MORE_KEYS = -7, DEFAULT_KEYS = -8, PICK_SAVE = -9, PICK_LOAD = -10 };
typedef struct {
    int page, unlocked;
    char label[96], preview[64];
} Level;
typedef struct {
    int level, skill;
    char date[32];
} Slot;
static struct {
    int resume, skill, count, checkpoint, slots, current;
    const SpSave *running;
    Slot saved[SP_SLOTS];
    char labels[LABELS][96];
    char art[10][3][64];
    Level levels[27];
} menu;

static void DescribeSlot(Slot *slot, int level, int skill, time_t stamp)
{
    slot->level = level;
    slot->skill = skill;
    struct tm *local = localtime(&stamp);
    if (!local || !strftime(slot->date,sizeof(slot->date),"%Y-%m-%d %H:%M",local))
        slot->date[0] = 0;
}

int SpWindowRead(void)
{
    char line[256];
    if (!fgets(line,sizeof(line),stdin) ||
        sscanf(line,"%d %d %d",&menu.resume,&menu.skill,&menu.count) != 3 ||
        (unsigned)menu.resume > 1 || (unsigned)menu.skill > 3 || menu.count != 27)
        return 0;
    for (int i = 0; i < LABELS; ++i)
        if (!fgets(line,sizeof(line),stdin) || sscanf(line,"%95[A-Za-z0-9_]",menu.labels[i]) != 1)
            return 0;
    for (int i = 0; i < 10; ++i)
        if (!fgets(line,sizeof(line),stdin) ||
            sscanf(line,"%63[a-z0-9_-] %63[a-z0-9_-] %63[a-z0-9_-]",
                   menu.art[i][0],menu.art[i][1],menu.art[i][2]) != 3)
            return 0;
    unsigned levels[10] = {0};
    for (int i = 0; i < menu.count; ++i) {
        Level *level = menu.levels+i;
        if (!fgets(line,sizeof(line),stdin) ||
            sscanf(line,"%d %d %95[A-Za-z0-9_] %63[a-z0-9_-]",&level->page,&level->unlocked,
                   level->label,level->preview) != 4 ||
            level->page < 1 || level->page > 10 || (unsigned)level->unlocked > 1 ||
            ++levels[level->page-1] > 10)
            return 0;
    }
    menu.slots = getenv("COD2_CAMPAIGN_SLOTS") != NULL;
    if (menu.slots) {
        if (!fgets(line,sizeof(line),stdin) ||
            sscanf(line,"slots %d %d",&menu.current,&menu.checkpoint) != 2 ||
            menu.current < -1 || menu.current >= menu.count || menu.checkpoint < 0) return 0;
        for (int i = 0; i < SP_SLOTS; ++i) {
            if (!fgets(line,sizeof(line),stdin)) return 0;
            int level, skill;
            long long stamp;
            if (!strncmp(line,"empty",5)) menu.saved[i].level = -1;
            else if (!strncmp(line,"damaged",7)) menu.saved[i].level = -2;
            else if (sscanf(line,"saved %d %d %lld",&level,&skill,&stamp) == 3 &&
                     (unsigned)level < menu.count && (unsigned)skill < 4)
                DescribeSlot(menu.saved+i,level,skill,(time_t)stamp);
            else return 0;
        }
    }
    return 1;
}

static int WriteChoice(const char *name, const char *choice, int code)
{
    FILE *out = fopen(name,"wb");
    if (!out) return SP_MENU_ERROR;
    int ok = fprintf(out,"%s\n",choice) > 0;
    if (fclose(out)) ok = 0;
    return ok ? code : SP_MENU_ERROR;
}

int SpWindowNext(const char *target, unsigned skill)
{
    char line[112];
    if (skill > 3 || !target || strlen(target) >= 96) return SP_MENU_ERROR;
    snprintf(line,sizeof(line),"%s %u",*target ? target : "-",skill);
    return WriteChoice("next-stage",line,21);
}

typedef struct {
    int screen, root, page, chosen, cursor, count;
    int bank, capture, code, slot, saved, difficulty;
    const char *reason, *values[12];
    const char *title, *text[12];
    int action[12], enabled[12];
} Panel;

static void Row(Panel *p, const char *name, int action, int enabled)
{
    int i = p->count++;
    p->text[i] = name;
    p->values[i] = NULL;
    p->action[i] = action;
    p->enabled[i] = enabled;
}

static const char *Label(int i)
{
    /* A direct stage has no external menu controller. */
    static const char *const fallback[] = {"MENU_RESUMEGAME","MENU_NEWGAME","MENU_MISSION_SELECT",
        "MENU_CREDITS","MENU_QUIT","MENU_BACKTOGAME","MENU_RESTART_LEVEL","MENU_YES","MENU_NO"};
    if (menu.count) return menu.labels[i];
    /* Difficulty and chapter names exist only in the controller's menu. */
    return (unsigned)i < sizeof(fallback)/sizeof(*fallback) ? fallback[i] : "";
}

static void Value(Panel *p, const char *label, int action, const char *value)
{
    Row(p,label,action,1);
    p->values[p->count-1] = value;
}

static void Open(Panel *p, int screen)
{
    p->screen = screen;
    p->count = p->cursor = 0;
    if (screen == HOME || screen == PAUSE || screen == FAILED) p->root = screen;
    switch (screen) {
    case HOME:
        p->title = "MENU_MAIN_MENU";
        for (int i = RESUME; i < QUIT; ++i) Row(p,Label(i),i,i != RESUME || menu.resume);
        if (menu.slots) Row(p,"MENU_LOADGAME",PICK_LOAD,1);
        Row(p,"MENU_OPTIONS",EDIT_OPTIONS,1);
        Row(p,Label(QUIT),QUIT,1);
        break;
    case PAUSE:
    case FAILED:
        p->title = screen == PAUSE ? "CGAME_PAUSED" : "GAME_MISSIONFAILED";
        if (screen == PAUSE)
            Row(p,Label(BACK_TO_GAME),BACK_TO_GAME,1);
        else {
            if (p->reason && *p->reason) Row(p,p->reason,0,-1);
            if (menu.checkpoint) Row(p,"MENU_LOAD_LAST_SAVE",RETRY,1);
        }
        Row(p,Label(RESTART),RESTART,1);
        if (menu.count) {
            if (!getenv("COD2_CAMPAIGN_CREDITS") &&
                (!getenv("COD2_CAMPAIGN_MAP") || strcmp(getenv("COD2_CAMPAIGN_MAP"),"credits")))
                Row(p,"MENU_CHANGE_DIFFICULTY",CHANGE,1);
            Row(p,Label(LIST),LIST,1);
            if (menu.slots) {
                if (screen == PAUSE && menu.current >= 0 && menu.checkpoint &&
                    SpPathEnv("COD2_CAMPAIGN_PROFILE"))
                    Row(p,"MENU_SAVE",PICK_SAVE,1);
                Row(p,"MENU_LOADGAME",PICK_LOAD,1);
            }
            if (screen == PAUSE) Row(p,"MENU_OPTIONS",EDIT_OPTIONS,1);
            Row(p,"MENU_MAIN_MENU",RETURN_TO_MENU,1);
        }
        Row(p,Label(QUIT),QUIT,1);
        break;
    case LOAD_LIST:
    case SAVE_LIST: {
        int load = screen == LOAD_LIST, offered = 0;
        p->title = load ? "MENU_LOADGAME" : "Save last checkpoint";
        if (load && menu.checkpoint && menu.current >= 0)
            Value(p,menu.levels[menu.current].label,0,"MENU_LOAD_LAST_SAVE");
        for (int i = 0; i < SP_SLOTS; ++i) {
            Slot *slot = menu.saved+i;
            if (slot->level >= 0)
                Value(p,menu.levels[slot->level].label,i+1,slot->date);
            else if (slot->level == -2)
                Row(p,"Cannot read this save",i+1,load ? -1 : 1);
            else if (!load && !offered) {
                Row(p,"New save",i+1,1);
                offered = 1;
            }
        }
        if (!p->count) Row(p,"No saved games",0,-1);
        Row(p,"MENU_BACK",BACK,1);
        break;
    }
    case CONFIRM_SAVE:
    case CONFIRM_LOAD: {
        Slot *slot = menu.saved+p->slot-1;
        p->title = screen == CONFIRM_LOAD ? "Restore this campaign and its ranks?" : "Replace this save?";
        if (slot->level >= 0) {
            Row(p,menu.levels[slot->level].label,0,-1);
            p->values[0] = Label(SKILL+slot->skill);
        }
        Row(p,Label(YES),YES,1);
        Row(p,"MENU_CANCEL",BACK,1);
        p->cursor = p->count-1;
        break;
    }
    case SAVE_RESULT:
    case LOAD_ERROR:
        p->title = screen == LOAD_ERROR ? "Could not load this save" :
                   p->saved ? "Checkpoint saved" : "MENU_SAVE_ERROR";
        Row(p,"MENU_OK",BACK,1);
        break;
    case OPTIONS:
        p->title = "MENU_OPTIONS";
        Row(p,"MENU_CONTROLS",EDIT_KEYS,1);
        Value(p,"MENU_MOUSE_SENSITIVITY",SP_SENSITIVITY,SpOptionText(SP_SENSITIVITY));
        Value(p,"MENU_INVERT_MOUSE",SP_INVERT,SpOptionText(SP_INVERT));
        Value(p,"MENU_SUBTITLES",SP_SUBTITLES,SpOptionText(SP_SUBTITLES));
        Row(p,"Battle detail",SP_BATTLE_DETAIL,SpBattleTable() ? 1 : -1);
        p->values[p->count-1] = SpOptionText(SP_BATTLE_DETAIL);
        Value(p,"MENU_MASTER_VOLUME",SP_VOLUME,SpOptionText(SP_VOLUME));
        Row(p,"Controller",0,-1);
        p->values[p->count-1] = "MENU_OFF";
        Row(p,"MENU_SET_DEFAULT_CONTROLS",DEFAULT_KEYS,1);
        Row(p,"MENU_BACK",BACK,1);
        break;
    case DETAIL:
        p->title = "Battle detail";
        Row(p,"How many distant soldiers you see, and how much fire and smoke.",0,-1);
        Row(p,"Reduced can help if the game stutters.",0,-1);
        Row(p,"It starts with the next mission.",0,-1);
        Value(p,"Full",0,SpReducedDetail() ? NULL : "Current");
        Value(p,"Reduced",1,SpReducedDetail() ? "Current" : NULL);
        Row(p,"MENU_BACK",BACK,1);
        p->cursor = 3+SpReducedDetail();
        break;
    case DETAIL_CHANGED:
        p->title = SpReducedDetail() ? "Battle detail: Reduced" : "Battle detail: Full";
        Row(p,"Your next mission starts with it.",0,-1);
        Row(p,"To use it in this one, restart the mission from the beginning.",0,-1);
        Row(p,"Keep playing",BACK_TO_GAME,1);
        Row(p,"Restart mission",RESTART,1);
        break;
    case CONTROLS: {
        static const int first[] = {SP_KEY_FORWARD,SP_KEY_ATTACK,SP_KEY_USE,SP_KEY_CONTROLS};
        static const char *titles[] = {"MENU_MOVE","MENU_SHOOT","MENU_INTERACT"};
        p->title = titles[p->bank];
        for (int i = first[p->bank]; i < first[p->bank+1]; ++i)
            Value(p,SpControlName(i),i,SpControlKey(i));
        Row(p,titles[(p->bank+1)%3],MORE_KEYS,1);
        Row(p,"MENU_BACK",BACK,1);
        break;
    }
    case CAPTURE_KEY:
        p->title = "Press a key or mouse button";
        Row(p,SpControlName(p->capture),0,-1);
        p->values[0] = SpControlKey(p->capture);
        Row(p,"MENU_CANCEL",BACK,1);
        break;
    case SWAP_KEYS:
    case RESET_KEYS:
        p->title = screen == SWAP_KEYS ? "Swap these keys?" : "Reset all controls?";
        if (screen == SWAP_KEYS) {
            int other = SpControlConflict(p->code);
            Row(p,SpControlName(p->capture),0,-1);
            p->values[0] = SpControlKey(p->capture);
            Row(p,SpControlName(other),0,-1);
            p->values[1] = SpControlKey(other);
        }
        Row(p,Label(YES),YES,1);
        Row(p,"MENU_CANCEL",BACK,1);
        p->cursor = p->count-1;
        break;
    case CHAPTERS:
        p->title = Label(LIST);
        for (int page = 1; page <= 10; ++page) {
            int open = 0;
            for (int i = 0; i < menu.count; ++i)
                if (menu.levels[i].page == page && menu.levels[i].unlocked) open = 1;
            Row(p,Label(CHAPTER+page-1),page,open);
        }
        Row(p,"MENU_BACK",BACK,1);
        break;
    case LEVELS:
        p->title = Label(CHAPTER+p->page-1);
        for (int i = 0; i < menu.count; ++i)
            if (menu.levels[i].page == p->page)
                Row(p,menu.levels[i].label,i,menu.levels[i].unlocked);
        Row(p,"MENU_BACK",BACK,1);
        break;
    case DIFFICULTY:
        p->title = "MENU_CHOOSESKILLLEVEL";
        for (int i = 0; i < 4; ++i) Row(p,Label(SKILL+i),i,1);
        Row(p,"MENU_BACK",BACK,1);
        p->cursor = menu.skill;
        break;
    case CONFIRM_MISSION:
    case CONFIRM_CHANGE:
        p->title = screen == CONFIRM_MISSION ? "Replace your last checkpoint?" :
                   "MENU_INGAME_DIFFICULTY_CHANGING";
        Row(p,"MENU_OK",YES,1);
        Row(p,"MENU_CANCEL",NO,1);
        p->cursor = 1;
        break;
    default:
        p->title = screen == CONFIRM_RESUME ? "MENU_RESUMEGAME_Q" : "MENU_RESTART_LEVEL_Q";
        Row(p,Label(YES),YES,1);
        Row(p,Label(NO),NO,1);
        p->cursor = 1;
    }
    while (p->enabled[p->cursor] <= 0) ++p->cursor;
}

enum { MORE = -3 };
static void Keep(Panel *p)
{
    const char *home = SpPathEnv("COD2_CAMPAIGN_PROFILE");
    p->saved = menu.running && SpProfileProgress(&menu.running->progress) &&
               menu.running->progress.data[SP_CURRENT_SKILL] < 4 &&
               SpKeepCheckpoint(home,p->slot,menu.running) == SP_OK;
    if (p->saved)
        DescribeSlot(menu.saved+p->slot-1,menu.current,
                     menu.running->progress.data[SP_CURRENT_SKILL],time(NULL));
    Open(p,SAVE_RESULT);
}

static int Select(Panel *p, int action)
{
    if (action == PICK_SAVE || action == PICK_LOAD) {
        Open(p,action == PICK_LOAD ? LOAD_LIST : SAVE_LIST);
        return MORE;
    }
    if (action == EDIT_OPTIONS) {
        Open(p,OPTIONS);
        return MORE;
    }
    if (action == BACK || (action == NO && (p->screen == CONFIRM_RESUME ||
            p->screen == CONFIRM_RESTART || p->screen == CONFIRM_CHANGE ||
            p->screen == CONFIRM_MISSION))) {
        if (p->screen == CONFIRM_MISSION) {
            Open(p,DIFFICULTY);
            p->cursor = p->difficulty;
            return MORE;
        }
        if (p->screen == HOME) return SP_MENU_QUIT;
        if (p->screen == PAUSE) return SP_MENU_RESUME;
        if (p->screen == FAILED) return SP_MENU_RETURN;
        Open(p,p->screen == CONFIRM_LOAD ? LOAD_LIST : p->screen == CONFIRM_SAVE ? SAVE_LIST :
             p->screen == CONTROLS || p->screen == RESET_KEYS || p->screen == DETAIL ? OPTIONS :
             p->screen == CAPTURE_KEY || p->screen == SWAP_KEYS ? CONTROLS :
             p->screen == LEVELS ? CHAPTERS :
             p->screen == DIFFICULTY && p->chosen >= 0 ? LEVELS : p->root);
        return MORE;
    }
    char choice[40];
    if (p->screen == CONFIRM_MISSION) {
        action = p->difficulty;
        p->screen = DIFFICULTY;
    } else if (p->screen == DIFFICULTY && p->chosen != CHANGE &&
               (p->root != HOME || menu.checkpoint)) {
        p->difficulty = action;
        Open(p,CONFIRM_MISSION);
        return MORE;
    }
    switch (p->screen) {
    case HOME:
        if (action == QUIT) return SP_MENU_QUIT;
        if (action == CREDITS) return WriteChoice("selection","credits",SP_MENU_SELECT);
        p->chosen = -1;
        Open(p,action == RESUME ? CONFIRM_RESUME : action == NEW_GAME ? DIFFICULTY : CHAPTERS);
        break;
    case LOAD_LIST:
        if (action == 0) return WriteChoice("selection","continue",SP_MENU_SELECT);
        p->slot = action;
        Open(p,CONFIRM_LOAD);
        break;
    case CONFIRM_LOAD:
        snprintf(choice,sizeof(choice),"load %d",p->slot);
        return WriteChoice("selection",choice,SP_MENU_SELECT);
    case SAVE_LIST:
        p->slot = action;
        if (menu.saved[action-1].level == -1) Keep(p);
        else Open(p,CONFIRM_SAVE);
        break;
    case CONFIRM_SAVE:
        Keep(p);
        break;
    case OPTIONS:
        if (action == EDIT_KEYS) {
            p->bank = 0;
            Open(p,CONTROLS);
        } else if (action == SP_BATTLE_DETAIL) Open(p,DETAIL);
        else if (action == DEFAULT_KEYS) Open(p,RESET_KEYS);
        else {
            SpChangeOption(action,1);
            p->values[p->cursor] = SpOptionText(action);
        }
        break;
    case DETAIL:
        if (action != SpReducedDetail()) SpChangeOption(SP_BATTLE_DETAIL,1);
        Open(p,p->root == PAUSE && menu.running &&
             !!SpSavedDetail(&menu.running->progress) != SpReducedDetail() ? DETAIL_CHANGED : OPTIONS);
        break;
    case DETAIL_CHANGED:
        if (action == BACK_TO_GAME) return SP_MENU_RESUME;
        Open(p,CONFIRM_RESTART);
        break;
    case CONTROLS:
        if (action == MORE_KEYS) {
            p->bank = (p->bank+1)%3;
            Open(p,CONTROLS);
        } else {
            p->capture = action;
            Open(p,CAPTURE_KEY);
        }
        break;
    case SWAP_KEYS:
        SpControlAssign(p->capture,p->code);
        Open(p,CONTROLS);
        break;
    case RESET_KEYS:
        SpControlsReset();
        Open(p,OPTIONS);
        break;
    case CHAPTERS: p->page = action; Open(p,LEVELS); break;
    case LEVELS: p->chosen = action; Open(p,DIFFICULTY); break;
    case DIFFICULTY:
        if (p->chosen == CHANGE) snprintf(choice,sizeof(choice),"difficulty %d",action);
        else if (p->chosen < 0) snprintf(choice,sizeof(choice),"new %d",action);
        else snprintf(choice,sizeof(choice),"select %d %d",p->chosen,action);
        return WriteChoice("selection",choice,SP_MENU_SELECT);
    case CONFIRM_RESUME: return WriteChoice("selection","continue",SP_MENU_SELECT);
    case PAUSE:
    case FAILED:
        if (action == RETRY) return SP_MENU_RETRY;
        if (action == BACK_TO_GAME) return SP_MENU_RESUME;
        if (action == RETURN_TO_MENU) return SP_MENU_RETURN;
        if (action == QUIT) return SP_MENU_QUIT;
        Open(p,action == LIST ? CHAPTERS : action == CHANGE ? CONFIRM_CHANGE : CONFIRM_RESTART);
        break;
    case CONFIRM_CHANGE:
        p->chosen = CHANGE;
        Open(p,DIFFICULTY);
        break;
    case CONFIRM_RESTART: return SP_MENU_RESTART;
    }
    return MORE;
}

static const char *Preview(const Panel *p)
{
    int action = p->action[p->cursor];
    if (p->screen == CHAPTERS) return menu.art[action > 0 ? action-1 : 0][2];
    if (p->screen == LEVELS && action >= 0) return menu.levels[action].preview;
    if (p->screen == LEVELS) return menu.art[p->page-1][2];
    return NULL;
}

static int Hit(const Panel *p, int x, int y)
{
    int w,h;
    SDL_GetWindowSize(sdl_gl_window,&w,&h);
    if (!w || !h || x < 0 || y < 0) return -1;
    int column = x*640/w;
    if (column < 80 || column >= SpMenuRight(Preview(p))) return -1;
    int dy = y*480/h - SpMenuTop(p->count);
    return dy >= 0 && dy/30 < p->count ? dy/30 : -1;
}

static int Event(Panel *p, const SDL_Event *e)
{
    if (e->type == SDL_QUIT) return SP_MENU_QUIT;
    if (p->screen == CAPTURE_KEY) {
        if (e->type == SDL_KEYDOWN && !e->key.repeat) {
            if (e->key.keysym.sym == SDLK_ESCAPE) return Select(p,BACK);
            p->code = e->key.keysym.scancode;
        } else if (e->type == SDL_MOUSEBUTTONDOWN) {
            if (e->button.button == SDL_BUTTON_LEFT && Hit(p,e->button.x,e->button.y) == 1)
                return Select(p,BACK);
            p->code = -e->button.button;
        } else return MORE;
        int other = SpControlConflict(p->code);
        if (other == -2) return MORE;
        if (other >= 0 && other != p->capture) Open(p,SWAP_KEYS);
        else {
            SpControlAssign(p->capture,p->code);
            Open(p,CONTROLS);
        }
        return MORE;
    }
    if (e->type == SDL_MOUSEMOTION || e->type == SDL_MOUSEBUTTONDOWN) {
        int click = e->type == SDL_MOUSEBUTTONDOWN;
        int i = click ? Hit(p,e->button.x,e->button.y) : Hit(p,e->motion.x,e->motion.y);
        if (i >= 0 && p->enabled[i] > 0) {
            p->cursor = i;
            if (click && e->button.button == SDL_BUTTON_LEFT) return Select(p,p->action[i]);
        }
    }
    if (e->type != SDL_KEYDOWN) return MORE;
    SDL_Keycode key = e->key.keysym.sym;
    if (p->screen == OPTIONS && p->action[p->cursor] >= 0 &&
        (key == SDLK_LEFT || key == SDLK_RIGHT)) {
        int option = p->action[p->cursor];
        if (option == SP_BATTLE_DETAIL) return Select(p,option);
        if (!e->key.repeat || option == SP_SENSITIVITY || option == SP_VOLUME) {
            SpChangeOption(option,key == SDLK_RIGHT ? 1 : -1);
            p->values[p->cursor] = SpOptionText(option);
        }
    } else if (key == SDLK_UP || key == SDLK_DOWN) {
        do p->cursor = (p->cursor+(key == SDLK_UP ? -1 : 1)+p->count)%p->count;
        while (p->enabled[p->cursor] <= 0);
    } else if (!e->key.repeat) {
        if (key == SDLK_ESCAPE || key == SDLK_BACKSPACE) return Select(p,BACK);
        if (key == SDLK_RETURN || key == SDLK_KP_ENTER || key == SDLK_SPACE)
            return Select(p,p->action[p->cursor]);
    }
    return MORE;
}

static void Paint(const Panel *p)
{
    int action = p->action[p->cursor];
    int page = p->screen == CHAPTERS && action > 0 ? action :
               p->screen == LEVELS ? p->page : 1;
    SpMenuDraw(p->title,p->text,p->values,p->enabled,p->count,p->cursor,
               menu.art[page-1][0],menu.art[page-1][1],Preview(p));
}

static int ChooseRow(Panel *p, int action);

static int CheckInput(Panel *p, unsigned frame)
{
    int w,h;
    SDL_GetWindowSize(sdl_gl_window,&w,&h);
    SDL_Event click = {.button = {.type = SDL_MOUSEBUTTONDOWN, .button = SDL_BUTTON_LEFT,
                      .x = w/3, .y = (SpMenuTop(p->count)+75)*h/480}};
    SDL_Event enter = {.key = {.type = SDL_KEYDOWN, .keysym.sym = SDLK_RETURN}};
    SDL_Event down = {.key = {.type = SDL_KEYDOWN, .keysym.sym = SDLK_DOWN}};
    if (frame == 5) {
        SDL_Event key = {.key = {.type = SDL_KEYDOWN,.keysym.scancode = SDL_SCANCODE_R}};
        Uint8 held[SP_KEY_STATE] = {[SDL_SCANCODE_R]=1};
        int subtitles = SpShowSubtitles();
        if (ChooseRow(p,EDIT_OPTIONS) != MORE || ChooseRow(p,SP_SUBTITLES) != MORE ||
            SpShowSubtitles() == subtitles || ChooseRow(p,SP_SUBTITLES) != MORE ||
            ChooseRow(p,EDIT_KEYS) != MORE || ChooseRow(p,SP_KEY_FORWARD) != MORE ||
            Event(p,&key) != MORE || p->screen != SWAP_KEYS || ChooseRow(p,YES) != MORE ||
            strcmp(SpBinding("+forward"),"R") || strcmp(SpBinding("+reload"),"W") ||
            !SpControlDown(held,SP_KEY_FORWARD) || SpControlDown(held,SP_KEY_RELOAD) ||
            ChooseRow(p,BACK) != MORE || ChooseRow(p,DEFAULT_KEYS) != MORE ||
            ChooseRow(p,YES) != MORE || strcmp(SpBinding("+forward"),"W") ||
            ChooseRow(p,BACK) != MORE || p->screen != HOME) return 0;
    }
    if (frame == 7) {
        /* No disk writes. Exercise disabled rows and both cancel paths. */
        menu.saved[0] = (Slot){.level=0,.skill=3};
        menu.saved[1].level = -2;
        menu.saved[2].level = menu.saved[3].level = -1;
        Open(p,LOAD_LIST);
        if (ChooseRow(p,1) != MORE || p->screen != CONFIRM_LOAD || p->action[p->cursor] != BACK ||
            ChooseRow(p,BACK) != MORE || p->screen != LOAD_LIST ||
            ChooseRow(p,BACK) != MORE || p->screen != HOME) return 0;
        Open(p,PAUSE);
        Open(p,SAVE_LIST);
        if (p->count != 4 || ChooseRow(p,1) != MORE || p->screen != CONFIRM_SAVE ||
            ChooseRow(p,BACK) != MORE || p->screen != SAVE_LIST ||
            ChooseRow(p,BACK) != MORE || p->screen != PAUSE) return 0;
        Open(p,HOME);
    }
    if (frame == 10) return Event(p,&click) == MORE && p->screen == CHAPTERS;
    if (frame == 20) return Event(p,&enter) == MORE && p->screen == LEVELS;
    if (frame == 30) return Event(p,&enter) == MORE && p->screen == DIFFICULTY;
    if (frame == 40) {
        menu.checkpoint = 1;
        for (int i = 0; i < 2; ++i) {
            Open(p,i ? FAILED : PAUSE);
            if (ChooseRow(p,LIST) != MORE || Event(p,&enter) != MORE || Event(p,&enter) != MORE ||
                p->screen != DIFFICULTY || Event(p,&enter) != MORE || p->action[p->cursor] != NO ||
                Event(p,&enter) != MORE || p->screen != DIFFICULTY) return 0;
        }
        Open(p,FAILED);
        if (ChooseRow(p,RETRY) != SP_MENU_RETRY ||
            ChooseRow(p,RESTART) != MORE || ChooseRow(p,NO) != MORE || p->screen != FAILED ||
            ChooseRow(p,CHANGE) != MORE || p->screen != CONFIRM_CHANGE ||
            p->action[p->cursor] != NO || ChooseRow(p,YES) != MORE || p->screen != DIFFICULTY ||
            ChooseRow(p,BACK) != MORE || p->screen != FAILED) return 0;
        Open(p,PAUSE);
        if (ChooseRow(p,LIST) != MORE || ChooseRow(p,BACK) != MORE || p->screen != PAUSE ||
            ChooseRow(p,CHANGE) != MORE || ChooseRow(p,NO) != MORE || p->screen != PAUSE) return 0;
    }
    if (frame == 50) return Event(p,&down) == MORE && Event(p,&enter) == MORE &&
                            p->screen == CONFIRM_RESTART && p->action[p->cursor] == NO;
    if (frame == 60) return Event(p,&enter) == MORE && p->screen == PAUSE &&
                            Event(p,&enter) == SP_MENU_RESUME;
    return 1;
}

/* A session walks the same enabled rows as the keyboard. In particular,
   never open a locked chapter or write a selection on behalf of the UI. */
static int ChooseRow(Panel *p, int action)
{
    SDL_Event down = {.key = {.type = SDL_KEYDOWN, .keysym.sym = SDLK_DOWN}};
    SDL_Event enter = {.key = {.type = SDL_KEYDOWN, .keysym.sym = SDLK_RETURN}};
    for (int i = 0; i < p->count; ++i) {
        if (p->action[p->cursor] == action) return Event(p,&enter);
        if (Event(p,&down) != MORE) break;
    }
    return SP_MENU_ERROR;
}

static int SessionChoice(Panel *p, const char *choice)
{
    int index, skill;
    if (!strcmp(choice,"finished")) {
        /* Enter each mission's difficulty screen, then back out
           without writing a selection or changing the profile. */
        if (p->screen != HOME || p->enabled[RESUME] || ChooseRow(p,LIST) != MORE)
            return SP_MENU_ERROR;
        int checked = 0;
        for (int page = 1; page <= 10; ++page) {
            if (ChooseRow(p,page) != MORE || p->screen != LEVELS) return SP_MENU_ERROR;
            for (int i = 0; i < menu.count; ++i) {
                if (menu.levels[i].page != page) continue;
                if (ChooseRow(p,i) != MORE || p->screen != DIFFICULTY || p->chosen != i ||
                    ChooseRow(p,BACK) != MORE || p->screen != LEVELS) return SP_MENU_ERROR;
                ++checked;
            }
            if (ChooseRow(p,BACK) != MORE || p->screen != CHAPTERS) return SP_MENU_ERROR;
        }
        if (checked != menu.count || ChooseRow(p,BACK) != MORE || p->screen != HOME)
            return SP_MENU_ERROR;
        fprintf(stderr,"Campaign finished, Resume disabled, 10 chapters, %d missions checked\n",checked);
        return SP_MENU_CHECKED;
    }
    if (!strcmp(choice,"continue")) {
        if (ChooseRow(p,RESUME) != MORE) return SP_MENU_ERROR;
        return ChooseRow(p,YES);
    }
    if (sscanf(choice,"select %d %d",&index,&skill) == 2) {
        if ((unsigned)index >= menu.count || ChooseRow(p,LIST) != MORE ||
            ChooseRow(p,menu.levels[index].page) != MORE || ChooseRow(p,index) != MORE)
            return SP_MENU_ERROR;
    } else if (sscanf(choice,"new %d",&skill) != 1 || ChooseRow(p,NEW_GAME) != MORE)
        return SP_MENU_ERROR;
    if ((unsigned)skill >= 4) return SP_MENU_ERROR;
    int result = ChooseRow(p,skill);
    return result == MORE && p->screen == CONFIRM_MISSION ? ChooseRow(p,YES) : result;
}

/* Only --check-profile may write slots in a checked window. Exercise the
   ordinary enabled rows after Continue, then verify them in a new process. */
static int CheckPause(Panel *p, unsigned frame)
{
    if (!cl_paused->current.integer) return SP_MENU_ERROR;
    if (menu.slots && menu.checkpoint && !getenv("COD2_CAMPAIGN_SESSION")) {
        if (SpPathEnv("COD2_CAMPAIGN_READ_SLOT")) {
            if (frame == 5) {
                Uint8 held[SP_KEY_STATE] = {[SDL_SCANCODE_UP]=1};
                if (SpBattleTable() && (!SpReducedDetail() || SpSavedDetail(&menu.running->progress)))
                    return SP_MENU_ERROR;
                if (!SpControlDown(held,SP_KEY_FORWARD) || strcmp(SpBinding("+forward"),"UP") ||
                    ChooseRow(p,PICK_LOAD) != MORE || p->screen != LOAD_LIST)
                    return SP_MENU_ERROR;
            }
            if (frame == 15 && (ChooseRow(p,1) != MORE || p->screen != CONFIRM_LOAD ||
                                p->action[p->cursor] != BACK)) return SP_MENU_ERROR;
            if (frame < 25 || R_HasPendingScreenshot()) return MORE;
            if (ChooseRow(p,BACK) != MORE || ChooseRow(p,BACK) != MORE) return SP_MENU_ERROR;
            fprintf(stderr,"Campaign saved controls checked, subtitles %d\n",SpShowSubtitles());
        } else {
            if (frame == 5 && (ChooseRow(p,PICK_SAVE) != MORE || p->screen != SAVE_LIST))
                return SP_MENU_ERROR;
            if (frame == 15 && (ChooseRow(p,1) != MORE || p->screen != SAVE_RESULT || !p->saved))
                return SP_MENU_ERROR;
            if (frame == 25 && (ChooseRow(p,BACK) != MORE || ChooseRow(p,EDIT_OPTIONS) != MORE ||
                                ChooseRow(p,SP_SUBTITLES) != MORE)) return SP_MENU_ERROR;
            if (frame == 30 && SpBattleTable() &&
                (SpReducedDetail() || ChooseRow(p,SP_BATTLE_DETAIL) != MORE || p->screen != DETAIL ||
                 p->action[p->cursor] != 0)) return SP_MENU_ERROR;
            if (frame == 36 && SpBattleTable() &&
                (ChooseRow(p,1) != MORE || !SpReducedDetail() || p->screen != DETAIL_CHANGED ||
                 p->action[p->cursor] != BACK_TO_GAME || SpSavedDetail(&menu.running->progress)))
                return SP_MENU_ERROR;
            if (frame == 45) {
                if (SpBattleTable() &&
                    (ChooseRow(p,RESTART) != MORE || p->screen != CONFIRM_RESTART ||
                     p->action[p->cursor] != NO || ChooseRow(p,NO) != MORE ||
                     ChooseRow(p,EDIT_OPTIONS) != MORE)) return SP_MENU_ERROR;
                SDL_Event key = {.key = {.type = SDL_KEYDOWN,.keysym.scancode = SDL_SCANCODE_UP}};
                if (ChooseRow(p,EDIT_KEYS) != MORE || ChooseRow(p,SP_KEY_FORWARD) != MORE ||
                    Event(p,&key) != MORE || p->screen != CONTROLS) return SP_MENU_ERROR;
            }
            if (frame < 55 || R_HasPendingScreenshot()) return MORE;
            if (ChooseRow(p,BACK) != MORE || ChooseRow(p,BACK) != MORE) return SP_MENU_ERROR;
        }
    } else if (frame < 2) return MORE;
    SDL_Event back = {.key = {.type = SDL_KEYDOWN, .keysym.sym = SDLK_ESCAPE}};
    return p->screen == PAUSE ? Event(p,&back) : SP_MENU_ERROR;
}

/* Only checked, windowed sessions reach this driver. Let the failure
   panel draw before choosing an enabled row through the keyboard path. */
static int CheckFailure(Panel *p, unsigned frame)
{
    if (!cl_paused->current.integer || p->screen != FAILED) return SP_MENU_ERROR;
    if (frame < 6 || R_HasPendingScreenshot()) return MORE;
    const char *choice = getenv("COD2_CAMPAIGN_FAILURE_CHOICE");
    if (!choice) choice = menu.checkpoint ? "retry" : "restart";
    fprintf(stderr,"Campaign failure menu choice %s\n",choice);
    if (!strcmp(choice,"retry")) return ChooseRow(p,RETRY);
    if (!strcmp(choice,"menu")) return ChooseRow(p,RETURN_TO_MENU);
    if (!strcmp(choice,"quit")) return ChooseRow(p,QUIT);
    if (!strcmp(choice,"load")) {
        if (ChooseRow(p,PICK_LOAD) != MORE || p->screen != LOAD_LIST)
            return SP_MENU_ERROR;
        return ChooseRow(p,0);
    }
    if (!strcmp(choice,"mission"))
        return SessionChoice(p,"select 0 1");
    int change = !strcmp(choice,"difficulty");
    if (!change && strcmp(choice,"restart")) return SP_MENU_ERROR;
    if (ChooseRow(p,change ? CHANGE : RESTART) != MORE || p->action[p->cursor] != NO)
        return SP_MENU_ERROR;
    int result = ChooseRow(p,YES);
    if (!change) return result;
    return result == MORE && p->screen == DIFFICULTY ? ChooseRow(p,2) : SP_MENU_ERROR;
}

static int WindowMenu(int screen, int check, const char *reason)
{
    int paused = screen != HOME;
    Panel panel = {.reason=reason};
    Open(&panel,screen);
    if (screen == HOME && getenv("COD2_CAMPAIGN_LOAD_ERROR")) Open(&panel,LOAD_ERROR);
    SDL_SetRelativeMouseMode(SDL_FALSE);
    SDL_ShowCursor(SDL_ENABLE);
    if (paused) {
        Dvar_SetInt(cl_paused,1);
        SND_Update();
    }
    int result = MORE;
    extern int SpFrameLimit(void);
    int cap = SpFrameLimit();
    Uint32 interval = cap > 0 && cap < 30 ? (1000+cap-1)/cap : 34;
    for (unsigned frame = 0; result == MORE; ++frame) {
        Uint32 began = SDL_GetTicks();
        SDL_Event event;
        while (SDL_PollEvent(&event)) {
            if (check && event.type != SDL_QUIT) continue;
            result = Event(&panel,&event);
            if (result != MORE) break;
        }
        if (result != MORE) break;
        if (!check && (SDL_GetWindowFlags(sdl_gl_window) & (SDL_WINDOW_HIDDEN | SDL_WINDOW_MINIMIZED))) {
            SDL_Delay(100);
            continue;
        }
        if (check && paused) {
            result = screen == FAILED ? CheckFailure(&panel,frame) : CheckPause(&panel,frame);
            if (result != MORE) break;
        } else if (check && getenv("COD2_CAMPAIGN_SESSION")) {
            if (frame >= 6 && !R_HasPendingScreenshot())
                return SessionChoice(&panel,getenv("COD2_CAMPAIGN_SESSION"));
        } else if (check && !CheckInput(&panel,frame)) return SP_MENU_ERROR;
        if (check && frame > 60 && !R_HasPendingScreenshot()) {
            fprintf(stderr,"Campaign menu checked: %d missions, keyboard and mouse selection\n",menu.count);
            result = SP_MENU_QUIT;
            break;
        }
        if (check && frame > 100) return SP_MENU_ERROR;
        re.BeginFrame();
        re.ClearScreen(1,(float[]){.04f,.05f,.04f,1},1,0);
        re.DoneRenderingViews();
        Paint(&panel);
        if (check && frame < 60 && frame%10 == 2) R_ScreenshotCommand(R_SCREENSHOT_JPG);
        re.EndFrame();
        Uint32 elapsed = SDL_GetTicks()-began;
        if (check) SDL_Delay(10);
        else if (elapsed < interval) SDL_Delay(interval-elapsed);
    }
    if (paused) {
        Dvar_SetInt(cl_paused,0);
        SND_Update();
        if (!check && result == SP_MENU_RESUME) SDL_SetRelativeMouseMode(SDL_TRUE);
    }
    return result;
}

int SpWindowMenu(const SpSave *checkpoint, int check)
{
    menu.running = checkpoint;
    return WindowMenu(checkpoint ? PAUSE : HOME,check,NULL);
}

int SpMissionMenu(unsigned skill, const SpSave *checkpoint, int failed, const char *reason, int check)
{
    menu.running = checkpoint;
    menu.checkpoint = checkpoint->state.size != 0;
    if (skill < 4) menu.skill = skill;
    return WindowMenu(failed ? FAILED : PAUSE,check,reason);
}
