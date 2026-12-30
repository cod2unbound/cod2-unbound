#include "probe.h"
#include "overlay.h"
#include "window_menu.h"
#include <SDL_events.h>
#include <SDL_timer.h>

extern refexport_t re;
extern struct clientStatic_t cls;
extern void SND_Update(void), SND_SetListener(int, const float *, vec3_t *);
extern void R_ScreenshotCommand(GfxScreenshotType);
extern int R_HasPendingScreenshot(void);
extern int SpMixInterval(unsigned tick, unsigned ms);
extern void SpFilmDrain(void);
extern void SpFilmFinish(int check, int skip, unsigned interval);

static int Step(SpHost *host)
{
    return SpMissionTick(host);
}

int SpBriefing(SpMission *mission, int check, int skipCheck)
{
    SpHost *host = mission->world->host;
    SpPresentation *ui = &mission->display;
    int film = 0, skip = 0, frames = 0;
    vec3_t axis[3] = {{1,0,0},{0,1,0},{0,0,1}};
    SND_SetListener(0, host->state.eye, axis);
    Uint32 last = SDL_GetTicks();
    for (;;) {
        SDL_Event event;
        while (SDL_PollEvent(&event)) {
            if (event.type == SDL_QUIT) return check ? 1 : 0;
            if (!check && (event.type == SDL_MOUSEBUTTONDOWN ||
                (event.type == SDL_KEYDOWN && (event.key.keysym.sym == SDLK_SPACE ||
                 event.key.keysym.sym == SDLK_ESCAPE || event.key.keysym.sym == SDLK_RETURN))))
                skip = 1;
        }
        Uint32 now = SDL_GetTicks();
        if (!check && now - last < SP_TICK_MS) {
            SDL_Delay(1);
            continue;
        }
        last = check || now-last > 200 ? now : last+SP_TICK_MS;
        unsigned tick = host->state.tick;
        if (check && tick > 12000) {
            fprintf(stderr, "Briefing timed out at tick %u\n", tick);
            return 1;
        }
        if (skipCheck && tick == 50) skip = 1;
        if (skip && !ui->skip) {
            ui->skip = 1;
            if (!film && !SpEmit(host,host->entities[0].pose.id,"briefingskip"))
                return 1;
            fprintf(stderr, "Briefing skip tick %u\n", tick);
        }
        if (!SpAdvance(host,SP_TICK_MS,film ? NULL : Step,NULL,NULL) || mission->stop)
            return 1;
        cls.frametime = SP_TICK_MS;
        cls.realtime = host->state.tick*SP_TICK_MS;
        if (!SpPlaySounds(mission,NULL,0))
            return 1;
        int draw = !check || tick%20 == 0;
        if (draw) {
            re.BeginFrame();
            re.ClearScreen(1,(float[]){0,0,0,1},1,0);
        }
        if (ui->movie[0]) {
            film = SpFilm(ui, skip, check, draw);
            if (film < 0) return 1;
        } else if (draw) {
            SpFrame *f = SpFreeze(host);
            if (!f) return 1;
            SpOverlayDraw(mission,f,0,1);
            free(f);
        }
        if (draw) {
            re.DoneRenderingViews();
            if (check && !skipCheck && (tick == 60 || tick == 180) && !R_HasPendingScreenshot())
                R_ScreenshotCommand(R_SCREENSHOT_JPG);
            re.EndFrame();
            ++frames;
        }
        SND_Update();
        if (film) SpFilmDrain();
        if (skip) SpFilmFinish(check,1,SP_TICK_MS);
        if (check && !SpMixInterval(host->state.tick,SP_TICK_MS)) return 1;
        if (!skip) SpFilmFinish(check,0,SP_TICK_MS);
        if (!film && ui->transition) {
            fprintf(stderr, "Briefing %s at tick %u, %d rendered, next %s\n",
                    skip ? "skipped" : "ended", host->state.tick, frames, *ui->nextMap ? ui->nextMap : "(end)");
            if (check && (frames < 2 || (skipCheck && !skip))) return 1;
            if (check && !getenv("COD2_CAMPAIGN_SESSION")) return 0;
            const char *selected = getenv("COD2_CAMPAIGN_SKILL");
            return SpWindowNext(ui->nextMap,selected ? (unsigned)(*selected-'0') : 1);
        }
    }
}
