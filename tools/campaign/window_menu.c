/* Localized labels and availability come from the stock archive parser
   and validated profile. No command strings enter this event loop. */
#include "probe.h"
#include "window_menu.h"
#include <SDL.h>

extern SDL_Window *sdl_gl_window;
extern refexport_t re;
extern const dvar_t *cl_paused;
extern void Dvar_SetInt(const dvar_t *, int), SND_Update(void);
extern void R_ScreenshotCommand(GfxScreenshotType);
extern int R_HasPendingScreenshot(void);

enum { RESUME, NEW_GAME, LIST, CREDITS, QUIT, BACK_TO_GAME, RESTART, YES, NO,
       SKILL, CHAPTER = SKILL + 4, LABELS = CHAPTER + 10 };
enum { HOME, CHAPTERS, LEVELS, DIFFICULTY, CONFIRM_RESUME, PAUSE, CONFIRM_RESTART };
enum { BACK = -1, RETURN_TO_MENU = -2 };
typedef struct {
    int page, unlocked;
    char label[96];
} Level;
static struct {
    int resume, skill, count;
    char labels[LABELS][96];
    Level levels[27];
} menu;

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
    unsigned levels[10] = {0};
    for (int i = 0; i < menu.count; ++i) {
        Level *level = menu.levels+i;
        if (!fgets(line,sizeof(line),stdin) ||
            sscanf(line,"%d %d %95[A-Za-z0-9_]",&level->page,&level->unlocked,level->label) != 3 ||
            level->page < 1 || level->page > 10 || (unsigned)level->unlocked > 1 ||
            ++levels[level->page-1] > 10)
            return 0;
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
    int screen, page, chosen, cursor, count;
    const char *title, *text[12];
    int action[12], enabled[12];
} Panel;

static void Row(Panel *p, const char *name, int action, int enabled)
{
    int i = p->count++;
    p->text[i] = name;
    p->action[i] = action;
    p->enabled[i] = enabled;
}

static const char *Label(int i)
{
    /* A direct stage has no external menu controller. */
    static const char *const fallback[] = {"MENU_RESUMEGAME","MENU_NEWGAME","MENU_MISSION_SELECT",
        "MENU_CREDITS","MENU_QUIT","MENU_BACKTOGAME","MENU_RESTART_LEVEL","MENU_YES","MENU_NO"};
    return menu.count ? menu.labels[i] : fallback[i];
}

static void Open(Panel *p, int screen)
{
    p->screen = screen;
    p->count = p->cursor = 0;
    switch (screen) {
    case HOME:
        p->title = "MENU_MAIN_MENU";
        for (int i = RESUME; i <= QUIT; ++i) Row(p,Label(i),i,i != RESUME || menu.resume);
        break;
    case PAUSE:
        p->title = "CGAME_PAUSED";
        Row(p,Label(BACK_TO_GAME),BACK_TO_GAME,1);
        Row(p,Label(RESTART),RESTART,1);
        if (menu.count) Row(p,"MENU_MAIN_MENU",RETURN_TO_MENU,1);
        Row(p,Label(QUIT),QUIT,1);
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
    default:
        p->title = screen == CONFIRM_RESUME ? "MENU_RESUMEGAME_Q" : "MENU_RESTART_LEVEL_Q";
        Row(p,Label(YES),YES,1);
        Row(p,Label(NO),NO,1);
        p->cursor = 1;
    }
    while (!p->enabled[p->cursor]) ++p->cursor;
}

enum { MORE = -3 };
static int Select(Panel *p, int action)
{
    if (action == BACK || (action == NO && (p->screen == CONFIRM_RESUME || p->screen == CONFIRM_RESTART))) {
        if (p->screen == HOME) return SP_MENU_QUIT;
        if (p->screen == PAUSE) return SP_MENU_RESUME;
        Open(p,p->screen == CONFIRM_RESTART ? PAUSE : p->screen == LEVELS ? CHAPTERS :
             p->screen == DIFFICULTY && p->chosen >= 0 ? LEVELS : HOME);
        return MORE;
    }
    char choice[40];
    switch (p->screen) {
    case HOME:
        if (action == QUIT) return SP_MENU_QUIT;
        if (action == CREDITS) return WriteChoice("selection","credits",SP_MENU_SELECT);
        p->chosen = -1;
        Open(p,action == RESUME ? CONFIRM_RESUME : action == NEW_GAME ? DIFFICULTY : CHAPTERS);
        break;
    case CHAPTERS: p->page = action; Open(p,LEVELS); break;
    case LEVELS: p->chosen = action; Open(p,DIFFICULTY); break;
    case DIFFICULTY:
        if (p->chosen < 0) snprintf(choice,sizeof(choice),"new %d",action);
        else snprintf(choice,sizeof(choice),"select %d %d",p->chosen,action);
        return WriteChoice("selection",choice,SP_MENU_SELECT);
    case CONFIRM_RESUME: return WriteChoice("selection","continue",SP_MENU_SELECT);
    case PAUSE:
        if (action == BACK_TO_GAME) return SP_MENU_RESUME;
        if (action == RETURN_TO_MENU) return SP_MENU_RETURN;
        if (action == QUIT) return SP_MENU_QUIT;
        Open(p,CONFIRM_RESTART);
        break;
    case CONFIRM_RESTART: return SP_MENU_RESTART;
    }
    return MORE;
}

static int Hit(const Panel *p, int x, int y)
{
    int w,h;
    SDL_GetWindowSize(sdl_gl_window,&w,&h);
    if (!w || !h || x < w/6 || x >= 5*w/6 || y < 0) return -1;
    int dy = y*480/h - 103;
    return dy >= 0 && dy/30 < p->count ? dy/30 : -1;
}

static int Event(Panel *p, const SDL_Event *e)
{
    if (e->type == SDL_QUIT) return SP_MENU_QUIT;
    if (e->type == SDL_MOUSEMOTION || e->type == SDL_MOUSEBUTTONDOWN) {
        int click = e->type == SDL_MOUSEBUTTONDOWN;
        int i = click ? Hit(p,e->button.x,e->button.y) : Hit(p,e->motion.x,e->motion.y);
        if (i >= 0 && p->enabled[i]) {
            p->cursor = i;
            if (click && e->button.button == SDL_BUTTON_LEFT) return Select(p,p->action[i]);
        }
    }
    if (e->type != SDL_KEYDOWN) return MORE;
    SDL_Keycode key = e->key.keysym.sym;
    if (key == SDLK_UP || key == SDLK_DOWN) {
        do p->cursor = (p->cursor+(key == SDLK_UP ? -1 : 1)+p->count)%p->count;
        while (!p->enabled[p->cursor]);
    } else if (!e->key.repeat) {
        if (key == SDLK_ESCAPE || key == SDLK_BACKSPACE) return Select(p,BACK);
        if (key == SDLK_RETURN || key == SDLK_KP_ENTER || key == SDLK_SPACE)
            return Select(p,p->action[p->cursor]);
    }
    return MORE;
}

int SpWindowMenu(int paused, int check)
{
    Panel panel = {0};
    Open(&panel,paused ? PAUSE : HOME);
    SDL_SetRelativeMouseMode(SDL_FALSE);
    SDL_ShowCursor(SDL_ENABLE);
    if (paused) {
        Dvar_SetInt(cl_paused,1);
        SND_Update();
    }
    int result = MORE;
    for (unsigned frame = 0; result == MORE; ++frame) {
        SDL_Event event;
        while (SDL_PollEvent(&event)) {
            if (check && event.type != SDL_QUIT) continue;
            result = Event(&panel,&event);
            if (result != MORE) break;
        }
        if (result != MORE) break;
        if (check && frame == 10) {
            int w,h;
            SDL_GetWindowSize(sdl_gl_window,&w,&h);
            SDL_Event click = {.button = {.type = SDL_MOUSEBUTTONDOWN, .button = SDL_BUTTON_LEFT,
                                           .x = w/2, .y = 178*h/480}};
            SDL_Event enter = {.key = {.type = SDL_KEYDOWN, .keysym.sym = SDLK_RETURN}};
            if (Event(&panel,&click) != MORE || panel.screen != CHAPTERS ||
                Event(&panel,&enter) != MORE || panel.screen != LEVELS) return SP_MENU_ERROR;
        }
        if (check && frame > 20 && !R_HasPendingScreenshot()) {
            fprintf(stderr,"Campaign menu checked: %d missions, keyboard and mouse selection\n",menu.count);
            result = SP_MENU_QUIT;
            break;
        }
        if (check && frame > 60) return SP_MENU_ERROR;
        re.BeginFrame();
        re.ClearScreen(1,(float[]){.04f,.05f,.04f,1},1,0);
        re.DoneRenderingViews();
        SpMenuDraw(panel.title,panel.text,panel.enabled,panel.count,panel.cursor);
        if (check && (frame == 2 || frame == 12)) R_ScreenshotCommand(R_SCREENSHOT_JPG);
        re.EndFrame();
        SDL_Delay(10);
    }
    if (paused) {
        Dvar_SetInt(cl_paused,0);
        SND_Update();
        if (result == SP_MENU_RESUME) SDL_SetRelativeMouseMode(SDL_TRUE);
    }
    return result;
}
