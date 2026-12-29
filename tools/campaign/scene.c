/* One local scene. Only a published frame crosses into presentation. */
#include "probe.h"
#include "player.h"
#include <SDL.h>

extern SDL_Window *sdl_gl_window;
extern struct clientStatic_t cls;
extern refexport_t re;
extern clipMap_t cm;
extern void Com_LoadBsp(const char *), Com_UnloadBsp(void);
extern void CM_LoadMap(const char *, int *);
extern void Mantle_CreateAnims(void *(*)(int)), *Hunk_AllocXAnimServer(int);
extern void AnglesToAxis(const float *, vec3_t *);
extern void CL_ResetSkeletonCache(int);
extern GfxEntity *R_AddRefEntityToScene(const GfxEntity *, GfxModel, const centity_t *);
extern void Com_LoadSoundAliases(const char *, const char *, snd_alias_system_t);
extern snd_alias_t *Com_PickSoundAlias(const char *);
extern const char *Com_SurfaceTypeToName(int);
extern void SND_SetListener(int, const float *, vec3_t *);
extern void SND_Update(void), SND_Shutdown(void);
extern int SND_PlaySoundAlias(const snd_alias_t *, int, const float *, int, snd_alias_system_t);
extern void R_ScreenshotCommand(GfxScreenshotType);
extern int R_HasPendingScreenshot(void);

typedef struct {
    int check, steps;
    GfxBrushModel **brushes;
    unsigned numBrushes;
    float start[3];
    float distance;
} View;

static int Move(SpHost *host)
{
    SpPlayer *player = host->context;
    int first = player->ps.eventSequence;
    if (!SpPlayerStep(player))
        return 0;
    for (int i = first; i < player->ps.eventSequence; i++) {
        int event = player->ps.events[i & 3];
        if (event < 1 || event > 46)
            continue;
        char step[48];
        snprintf(step, sizeof(step), "step_%s_plr_%s", event <= 23 ? "run" : "walk",
                 Com_SurfaceTypeToName((event - 1) % 23));
        if (!SpEmit(host, host->entities[0].pose.id, step))
            return 0;
    }
    return 1;
}

static void DrawScene(const SpFrame *frame, void *ctx)
{
    const SpClock *s = &frame->state;
    View *view = ctx;
    refdef_t camera = {0};
    camera.width = cls.vidConfig.width;
    camera.height = cls.vidConfig.height;
    camera.fov_y = 60;
    camera.fov_x = atanf(tanf((float)M_PI / 6) * camera.width / camera.height) * (360 / (float)M_PI);
    camera.time = s->tick * SP_TICK_MS;
    camera.zNear = 4;
    memcpy(camera.vieworg, s->eye, sizeof(camera.vieworg));
    AnglesToAxis(s->viewAngles, camera.viewaxis);
    cls.frametime = SP_TICK_MS;
    cls.realtime = camera.time;
    SND_SetListener(0, camera.vieworg, camera.viewaxis);
    for (unsigned i = 0; i < frame->commands; i++) {
        const char *name = frame->events[i].name;
        if (strncmp(name, "step_", 5))
            continue;
        const snd_alias_t *sound = Com_PickSoundAlias(name);
        int playback = sound ? SND_PlaySoundAlias(sound, 0, camera.vieworg, 0, SASYS_CGAME) : 0;
        if (view->check)
            fprintf(stderr, "Footstep %s playback %d\n", name, playback);
        if (playback > 0)
            ++view->steps;
    }
    SND_Update();
    re.BeginFrame();
    re.ClearScene();
    CL_ResetSkeletonCache(0);
    for (unsigned i = 0; i < frame->count; i++) {
        const SpPose *pose = frame->poses + i;
        if (!pose->model || pose->model >= view->numBrushes || !view->brushes[pose->model])
            continue;
        GfxEntity entity = {.reType = (refEntityType_t)3, .renderFxFlags = 0x40};
        GfxModel model = {.bmodel = view->brushes[pose->model]};
        memcpy(entity.origin, pose->origin, sizeof(entity.origin));
        AnglesToAxis(pose->angles, entity.axis);
        R_AddRefEntityToScene(&entity, model, NULL);
    }
    re.RenderScene(&camera);
    re.EndView(0);
    re.DoneRenderingViews();
    if (view->check && (s->tick == 6 || s->tick == 30))
        R_ScreenshotCommand(R_SCREENSHOT_JPG);
    re.EndFrame();
    if (view->check) {
        if (s->tick == 1)
            memcpy(view->start, s->eye, sizeof(view->start));
        view->distance = hypotf(s->eye[0] - view->start[0], s->eye[1] - view->start[1]);
        fprintf(stderr, "tick %u eye %.2f %.2f %.2f yaw %.2f travel %.2f sounds %d\n",
                s->tick, s->eye[0], s->eye[1], s->eye[2], s->viewAngles[1], view->distance, view->steps);
    }
}

/* Test events stay on our own SDL queue, never the system input stream. */
static int Replay(unsigned tick)
{
    SDL_Event event = {0};
    if (tick == 10 || tick == 30) {
        event.type = tick == 10 ? SDL_KEYDOWN : SDL_KEYUP;
        event.key.keysym.scancode = SDL_SCANCODE_W;
    } else if (tick == 24) {
        event.type = SDL_MOUSEMOTION;
        event.motion.xrel = -150;
        event.motion.yrel = 20;
    } else {
        return 1;
    }
    return SDL_PushEvent(&event) == 1;
}

static int Input(SpPlayer *player, int check, Uint8 *keys)
{
    SpInput *in = &player->input;
    SDL_Event event;
    while (SDL_PollEvent(&event)) {
        if (event.type == SDL_QUIT || (event.type == SDL_KEYDOWN && event.key.keysym.sym == SDLK_ESCAPE))
            return 0;
        if (event.type == SDL_KEYDOWN || event.type == SDL_KEYUP) {
            unsigned key = event.key.keysym.scancode;
            if (key < SDL_NUM_SCANCODES && (!check || !event.key.windowID))
                keys[key] = event.type == SDL_KEYDOWN;
        }
        if (event.type == SDL_MOUSEMOTION && (check ? !event.motion.windowID : SDL_GetRelativeMouseMode())) {
            in->yaw -= event.motion.xrel * .1f;
            in->pitch = fminf(85, fmaxf(-85, in->pitch + event.motion.yrel * .1f));
        }
        if (!check && event.type == SDL_WINDOWEVENT) {
            if (event.window.event == SDL_WINDOWEVENT_FOCUS_LOST) {
                memset(keys, 0, SDL_NUM_SCANCODES);
                SDL_SetRelativeMouseMode(SDL_FALSE);
            }
            if (event.window.event == SDL_WINDOWEVENT_FOCUS_GAINED)
                SDL_SetRelativeMouseMode(SDL_TRUE);
        }
    }
    in->forward = (keys[SDL_SCANCODE_W] - keys[SDL_SCANCODE_S]) * 127;
    in->right = (keys[SDL_SCANCODE_D] - keys[SDL_SCANCODE_A]) * 127;
    in->buttons = (keys[SDL_SCANCODE_SPACE] ? 0x400 : 0) |
                  (keys[SDL_SCANCODE_C] ? 0x200 : 0) | (keys[SDL_SCANCODE_Z] ? 0x100 : 0);
    in->use = keys[SDL_SCANCODE_E];
    return 1;
}

/* The VM runs in isolation. Transfer values only, before the first tick. */
static int Opening(SpPose *player)
{
    const char *line = getenv("COD2_CAMPAIGN_OPENING");
    if (!line)
        return 1;
    float v[14];
    for (unsigned i = 0; i < 14; i++) {
        char *end;
        v[i] = strtof(line, &end);
        if (end == line || !isfinite(v[i]) || fabsf(v[i]) > 1000000)
            return 0;
        line = end;
    }
    if (*line || v[6] < 0 || v[13] < 0)
        return 0;
    memcpy(player->origin, v, sizeof(player->origin));
    memcpy(player->angles, v+3, sizeof(player->angles));
    if (v[6] > 0)
        re.SetCullDist(v[6]);
    if (v[8] > v[7]) {
        for (unsigned i = 9; i <= 12; i++)
            if (v[i] < 0 || v[i] > 1)
                return 0;
        re.SetFog(1, v[7], v[8], (int)lroundf(v[10]*255), (int)lroundf(v[11]*255), (int)lroundf(v[12]*255), v[9]);
        re.SwitchFog(1, 0, (int)lroundf(v[13]*1000));
    }
    return 1;
}

int SpScene(int check)
{
    const char *path = "maps/moscow.d3dbsp";
    int checksum;
    SpHost host = {0};
    SpWorld world;
    SpPlayer player;
    View view = {.check = check};
    if (!sdl_gl_window || !SpBegin(&host, 32768, 1))
        return 1;
    SDL_SetWindowTitle(sdl_gl_window, "Campaign");
    Com_LoadBsp(path);
    CM_LoadMap(path, &checksum);
    SpRecord *records = SpAlloc(&host, host.capacity * sizeof(*records));
    if (!records || !SpSpawn(&host) || !SpParse(&host, records, cm.entityString, cm.numEntityChars) ||
        !SpPrepare(&world, &host, records, "moscow") || !world.start.generation)
        return 1;

    host.context = &player;
    Mantle_CreateAnims(Hunk_AllocXAnimServer);
    re.LoadWorld(path, NULL);
    if (!Opening(&host.entities[0].pose))
        return 1;
    SpPlayerInit(&player, &world);
    view.numBrushes = cm.numSubModels;
    view.brushes = SpAlloc(&host, view.numBrushes * sizeof(*view.brushes));
    if (!view.brushes)
        return 1;
    for (unsigned i = 1; i < view.numBrushes; i++)
        view.brushes[i] = re.RegisterInlineModel(i);
    re.FinishLoadingModels();
    Com_LoadSoundAliases(path, "all_sp", SASYS_CGAME);
    re.EndRegistration();
    Com_UnloadBsp();
    fprintf(stderr, "Campaign ready: %s %dx%d, %u entities, %u triggers\n",
            path, cls.vidConfig.width, cls.vidConfig.height, host.count, world.triggers);
    if (!check && SDL_SetRelativeMouseMode(SDL_TRUE))
        fprintf(stderr, "Mouse capture failed: %s\n", SDL_GetError());
    Uint8 keys[SDL_NUM_SCANCODES] = {0};
    Uint32 last = SDL_GetTicks();
    int ok = 1;
    for (;;) {
        Uint32 now = SDL_GetTicks(), elapsed = now - last;
        if (elapsed < SP_TICK_MS) {
            SDL_Delay(1);
            continue;
        }
        last = check || elapsed > 200 ? now : last + SP_TICK_MS;
        if (check && host.state.tick >= 38 && (!R_HasPendingScreenshot() || host.state.tick >= 60))
            break;
        if (check && !Replay(host.state.tick)) {
            ok = 0;
            break;
        }
        if (!Input(&player, check, keys))
            break;
        if (!SpAdvance(&host, SP_TICK_MS, Move, DrawScene, &view)) {
            ok = 0;
            break;
        }
    }
    if (check && (host.state.tick < 38 || view.distance < 30 || !view.steps || R_HasPendingScreenshot() ||
                  fabsf(host.state.viewAngles[1] - 105) > .05f ||
                  fabsf(host.state.viewAngles[0] - 2) > .05f))
        ok = 0;
    if (!check)
        SDL_SetRelativeMouseMode(SDL_FALSE);
    SpEnd(&host);
    SND_Shutdown();
    re.Shutdown(1);
    return ok ? 0 : 1;
}
