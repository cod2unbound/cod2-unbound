/* One local scene. Only a published frame crosses into presentation. */
#include "probe.h"
#include "location.h"
#include "actor_vm.h"
#include "vehicle_view.h"
#include "calls_sound.h"
#include "player.h"
#include "picture.h"
#include "arms.h"
#include "rig.h"
#include "collision.h"
#include "trace_counts.h"
#include "overlay.h"
#include "drive.h"
#include "save_input.h"
#include "progress.h"
#include "window_menu.h"
#include "window_controls.h"
#include "run_file.h"
extern int SpBriefing(SpMission *, int, int);
extern int SpDriveEvents(void);
extern void Dvar_SetFloatByName(const char *, float);
#include <SDL_events.h>
#include <SDL_timer.h>

#ifdef SP_WINDOW_ICON
#include "campaign_icon.h"

static void WindowIcon(SDL_Window *window, int check)
{
    SDL_Surface *mark = SDL_CreateRGBSurfaceWithFormatFrom(spIconPixels, SP_ICON_SIZE,
        SP_ICON_SIZE, 32, SP_ICON_SIZE * 4, SDL_PIXELFORMAT_RGBA32);
    if (!mark) {
        fprintf(stderr, "Campaign icon: %s\n", SDL_GetError());
        return;
    }
    SDL_SetWindowIcon(window, mark);
    SDL_FreeSurface(mark);
    if (check)
        fprintf(stderr, "Campaign window: %s, icon %d\n", SDL_GetWindowTitle(window), SP_ICON_SIZE);
}
#endif

extern SDL_Window *sdl_gl_window;
extern const dvar_t *cl_sensitivity, *m_pitch, *m_yaw;
extern struct clientStatic_t cls;
extern refexport_t re;
extern clipMap_t cm;
extern void Com_LoadBsp(const char *), Com_UnloadBsp(void);
extern void CM_LoadMap(const char *, int *), CM_LinkWorld(void);
extern void Mantle_CreateAnims(void *(*)(int)), *Hunk_AllocXAnimServer(int);
extern void AnglesToAxis(const float *, vec3_t *);
extern void CL_ResetSkeletonCache(int);
extern GfxEntity *R_AddRefEntityToScene(const GfxEntity *, GfxModel, const centity_t *);
extern void Com_LoadSoundAliases(const char *, const char *, snd_alias_system_t);
extern snd_alias_t *Com_PickSoundAlias(const char *);
extern snd_alias_list_t *Com_FindSoundAlias(const char *);
static int HasAlias(const char *name) { return Com_FindSoundAlias(name) != NULL; }
extern const char *Com_SurfaceTypeToName(int);
extern void SND_SetListener(int, const float *, vec3_t *);
extern void SND_Update(void), SND_Shutdown(void);
extern int SpMixInterval(unsigned, unsigned);
extern int SND_PlaySoundAlias(const snd_alias_t *, int, const float *, int, snd_alias_system_t);
extern void R_ScreenshotCommand(GfxScreenshotType);
extern int R_HasPendingScreenshot(void);

static void ShutdownRenderer(void)
{
#if SP_BROWSER_WINDOW
    /* WebAssembly indirect calls must match the renderer definition. */
    ((void (*)(int))re.Shutdown)(1);
#else
    re.Shutdown(1);
#endif
}

typedef struct {
    int check, steps, list, failed, record, fixture, training, capture;
    int restoring, resumed, driving, sparse, headless, mix;
    unsigned resumeTick;
    SpPictures pictures;
    int triple, cut, lastPicture;
    unsigned drawnTick;
    float look[2], shown[2], applied[2];
    uint16_t soundTicks[SP_SOUNDS];
    SpMission *mission;
    TraceCheckCount simulation;
    TraceCheckCount presentation;
    GfxBrushModel **brushes;
    unsigned numBrushes;
    float start[3];
    float distance;
} View;

static int Move(SpHost *host)
{
    SpPlayer *player = host->context;
    int first = player->ps.eventSequence;
    SpVehicleInput(player->input.forward,player->input.right,player->input.buttons&1,player->input.use,player->input.pitch,player->input.yaw);
    if (!SpArmsInput(player) || !SpPlayerCommand(player,SpVehiclePassenger(player->scene)) || !SpArmsEvents(player, first))
        return 0;
    if (!SpMissionTick(host))
        return 0;
    SpMountedAim(player->scene,&player->input.pitch,&player->input.yaw);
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

static void LogView(View *view, const SpClock *s)
{
    if (view->check) {
        if (s->tick == 1)
            memcpy(view->start, s->eye, sizeof(view->start));
        view->distance = (float)hypot(s->eye[0] - view->start[0], s->eye[1] - view->start[1]);
        fprintf(stderr, "tick %u eye %.2f %.2f %.2f yaw %.2f travel %.2f sounds %d\n",
                s->tick, s->eye[0], s->eye[1], s->eye[2], s->viewAngles[1], view->distance, view->steps);
    }
}

static refdef_t Camera(View *view, const SpClock *s)
{
    refdef_t camera = {0};
    camera.width = cls.vidConfig.width;
    camera.height = cls.vidConfig.height;
    camera.fov_y = 60;
    camera.fov_x = atanf(tanf((float)M_PI / 6) * camera.width / camera.height) * (360 / (float)M_PI);
    camera.time = s->tick * SP_TICK_MS;
    camera.zNear = 4;
    camera.blurRadius = view->mission->display.blur;
    memcpy(camera.vieworg, s->eye, sizeof(camera.vieworg));
    float viewAngles[3];
    memcpy(viewAngles,s->viewAngles,sizeof(viewAngles));
    camera.blurRadius = fmaxf(camera.blurRadius,SpShockView(&view->mission->display,s->tick,viewAngles));
    SpShake(&view->mission->display,s->tick,s->eye,viewAngles);
    AnglesToAxis(viewAngles, camera.viewaxis);
    SpVehicleCamera(view->mission->world,&camera);
    return camera;
}

static void Render(View *view, const SpFrame *frame, refdef_t camera)
{
    const SpClock *s = &frame->state;
    if (view->mission->display.sunOverride) re.SetSunLightOverride(view->mission->display.sunColor);
    else re.ResetSunLightOverride();
    re.BeginFrame();
    re.ClearScene();
    CL_ResetSkeletonCache(0);
    /* Reserve the view weapon first and use its final zoom for culling. */
    SpArmsDraw(&camera,view->pictures.ready ? s->viewAngles : NULL);
    for (unsigned i = 0; i < frame->count; i++) {
        const SpPose *pose = frame->poses + i;
        unsigned brush = view->mission->world->bodies[pose->id.slot].brush;
        if (!brush) {
            if (!SpSceneModel(view->mission,pose,&camera)) view->failed = 1;
            continue;
        }
        if (brush >= view->numBrushes || !view->brushes[brush]) continue;
        GfxEntity entity = {.reType = (refEntityType_t)3, .renderFxFlags = 0x40};
        GfxModel model = {.bmodel = view->brushes[brush]};
        memcpy(entity.origin, pose->origin, sizeof(entity.origin));
        AnglesToAxis(pose->angles, entity.axis);
        R_AddRefEntityToScene(&entity, model, NULL);
    }
    if (!view->pictures.ready) SpVehicleEffects(view->mission->world,frame);
    extern void CallsDrawTracers(const SpPresentation *,unsigned,const refdef_t *);
    CallsDrawTracers(&view->mission->display,s->tick,&camera);
    extern void CG_AddMarks(void);
    CG_AddMarks();
    re.RenderScene(&camera);
    re.EndView(0);
    re.DoneRenderingViews();
    SpArmsReticle(&camera);
    SpOverlayDraw(view->mission, frame, view->list, 0);
    int capture = view->training ? (view->capture || (!view->resumed && (s->tick == 163 || s->tick == 820))) :
                  view->resumed ? (s->tick == view->resumeTick+1 || s->tick == view->resumeTick+50) :
                  view->fixture ? (s->tick == 107 || s->tick == 184) :
                  view->record ? (s->tick >= 80 && s->tick <= 1232 && !(s->tick % 4)) :
                  (s->tick == 163 || s->tick == 820 || view->capture);
    if (view->check && capture && (!view->triple || camera.time == (int)(s->tick*SP_TICK_MS))) {
        if (R_HasPendingScreenshot()) {
            fprintf(stderr,"Previous capture still pending at tick %u\n",s->tick);
            view->failed = 1;
        }
        else R_ScreenshotCommand(R_SCREENSHOT_JPG);
    }
    re.EndFrame();
}

static void Picture(View *view, float fraction)
{
    SpPictures *p = &view->pictures;
    SpFrame *frame = SpPictureAt(p,fraction);
    SpClock *s = &frame->state;
    /* Mouse movement is already on screen before the next command.
       Only interpolate the rest of the camera motion (e.g. a moving seat). */
    if (!view->mission->inventory.frozen && !*view->mission->display.menu) {
        for (int j = 0; j < 2; ++j) {
            if (p->camera)
                s->viewAngles[j] += (1-fraction)*view->applied[j];
            view->shown[j] = view->look[j];
            s->viewAngles[j] += view->shown[j];
        }
    }
    refdef_t camera = Camera(view,s);
    camera.time = (s->tick-1)*SP_TICK_MS+(int)lroundf(fraction*SP_TICK_MS);
    int delta = camera.time-view->lastPicture;
    spDrawTime = (SpDrawTime){p->continuous ? fraction : 1,
        delta < 0 || delta > 200 ? SP_TICK_MS : delta,view->drawnTick != s->tick};
    view->lastPicture = camera.time;
    view->drawnTick = s->tick;
    int savedTime = cls.realtime, savedDelta = cls.frametime;
    cls.realtime = camera.time;
    cls.frametime = spDrawTime.elapsed;
    if (view->triple)
        fprintf(stderr,"Picture %u %d eye %.5f %.5f %.5f yaw %.5f\n",
                s->tick,camera.time,s->eye[0],s->eye[1],s->eye[2],s->viewAngles[1]);
    Render(view,frame,camera);
    cls.realtime = savedTime;
    cls.frametime = savedDelta;
    spDrawTime = (SpDrawTime){1,SP_TICK_MS,1};
}

static void DrawScene(const SpFrame *frame, void *ctx)
{
    const SpClock *s = &frame->state;
    View *view = ctx;
    /* A frame is frozen after movement and scripts. Presentation can
       trace against the world, but replay does not repeat those queries. */
    TraceCheckCount *counts = SpTraceCounts();
    view->simulation = *counts;
    *counts = view->presentation;
    refdef_t camera = Camera(view,s);
    cls.frametime = SP_TICK_MS;
    cls.realtime = camera.time;
    SND_SetListener(0, camera.vieworg, camera.viewaxis);
    for (unsigned i = 0; !view->restoring && i < frame->commands; i++) {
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
    if (!SpPlaySounds(view->mission,view->soundTicks,view->restoring)) {
        fprintf(stderr,"Campaign sound schedule failed at tick %u\n",s->tick);
        view->failed = 1;
    }
    if (!view->restoring && !CallsMix(view->mission)) view->failed = 1;
    if (!view->restoring) SpVehicleSounds(view->mission->world,frame,view->check);
    SND_Update();
    if (view->mix && !view->restoring && s->tick && !SpMixInterval(s->tick,SP_TICK_MS))
        view->failed = 1;
    if (!view->headless) SpOverlayTick(view->mission,s,view->list);
    if (view->restoring) {
        SpArmsDiscardBursts();
        return;
    }
    if (view->driving) SpDriveCamera(&camera);
    if (!view->check || view->triple) {
        SpWorld *world = view->mission->world;
        int cut = view->cut || (world->blockedButtons & SP_CAMERA_CUT) || world->bodies[0].dead;
        SpPictureTake(&view->pictures,frame,cut);
        SpVehicleEffects(world,frame);
        SpArmsQueueBursts();
        if (view->triple) {
            for (int i = 1; i <= 3; ++i) Picture(view,i/3.f);
            LogView(view,s);
        }
        return;
    }
    if (view->headless || (view->sparse && !view->capture && !R_HasPendingScreenshot())) {
        LogView(view,s);
        SpArmsDiscardBursts();
        return;
    }
    if (view->training && !view->capture && s->tick % 20 && s->tick != 163 && s->tick != 820 &&
        !R_HasPendingScreenshot() && !*view->mission->display.menu && !SpArmsBurstPending(camera.time)) {
#if SP_BROWSER_WINDOW
        /* Preserve the full input timeline even between route captures.
           A frame-time measurement, in contrast, must draw every tick. */
        if (!getenv("SP_DRAW_EVERY_TICK")) {
            if (!view->driving) LogView(view,s);
            return;
        }
#else
        return;
#endif
    }
    Render(view,frame,camera);
    LogView(view,s);
}

/* Test events stay on our own SDL queue, never the system input stream. */
static int Replay(unsigned tick, int fixture, int checkMark)
{
    typedef struct { unsigned tick; int key, down, dx, dy; } Action;
    static const Action throws[] = {
        {20, SDL_SCANCODE_G, 1}, {30, SDL_SCANCODE_G, 0},
        {64, SDL_SCANCODE_Q, 1}, {74, SDL_SCANCODE_Q, 0},
    };
    static const Action walk[] = {
        {165, 0, 0, -100, 0},
        {168, SDL_SCANCODE_W, 1},
        {213, 0, 0, -530, 0},
        {230, SDL_SCANCODE_W, 0},
        {410, SDL_SCANCODE_W, 1},
        {410, 0, 0, -820, 0},
        {418, 0, 0, 300, 0},
        {426, 0, 0, -300, 0},
        {434, 0, 0, -150, 0},
        {442, 0, 0, 150, 0},
        {450, 0, 0, 300, 0},
        {458, 0, 0, -600, 0},
        {466, 0, 0, 600, 0},
        {474, 0, 0, 300, 0},
        {482, 0, 0, 150, 0},
        {490, 0, 0, 150, 0},
        {498, 0, 0, 150, 0},
        {506, 0, 0, -600, 0},
        {514, 0, 0, 300, 0},
        {522, 0, 0, -150, 0},
        {530, 0, 0, -900, 0},
        {538, 0, 0, -150, 0},
        {546, 0, 0, 150, 0},
        {554, 0, 0, 150, 0},
        {562, SDL_SCANCODE_W, 0},
        {573, SDL_SCANCODE_W, 1},
        {573, 0, 0, 1050, 0},
        {589, 0, 0, 300, 0},
        {597, 0, 0, -750, 0},
        {605, 0, 0, 300, 0},
        {613, 0, 0, -150, 0},
        {621, 0, 0, -1050, 0},
        {629, 0, 0, 150, 0},
        {645, 0, 0, 150, 0},
        {653, SDL_SCANCODE_W, 0},
        {654, 0, 0, -270, 150},
        {659, SDL_SCANCODE_E, 1},
        {661, SDL_SCANCODE_E, 0},
        {674, 0, 0, 1980, -110},
        {682, -SDL_BUTTON_RIGHT, 1},
        {695, -SDL_BUTTON_RIGHT, 0},
        {701, -SDL_BUTTON_LEFT, 1},
        {703, -SDL_BUTTON_LEFT, 0},
        {732, SDL_SCANCODE_R, 1},
        {734, SDL_SCANCODE_R, 0},
        {742, 0, 0, 0, -20},
        {792, SDL_SCANCODE_1, 1},
        {794, SDL_SCANCODE_1, 0},
        {827, -SDL_BUTTON_LEFT, 1},
        {829, -SDL_BUTTON_LEFT, 0},
        {843, SDL_SCANCODE_TAB, 1},
        {862, SDL_SCANCODE_TAB, 0},
        {865, SDL_SCANCODE_W, 1},
        {865, 0, 0, 90, 0},
        {873, 0, 0, -300, 0},
        {881, 0, 0, 300, 0},
        {889, 0, 0, 150, 0},
        {897, 0, 0, 600, 0},
        {905, 0, 0, 450, 0},
        {913, 0, 0, -450, 0},
        {929, 0, 0, 150, 0},
        {937, 0, 0, -150, 0},
        {945, 0, 0, -600, 0},
        {953, 0, 0, -150, 0},
        {961, 0, 0, 150, 0},
        {969, 0, 0, -150, 0},
        {977, 0, 0, 150, 0},
        {993, SDL_SCANCODE_W, 0},
        {1136, 0, 0, 540, -91},
        {1140, -SDL_BUTTON_RIGHT, 1},
        {1164, -SDL_BUTTON_LEFT, 1},
        {1166, -SDL_BUTTON_LEFT, 0},
        {1204, 0, 0, 0, 67},
        {1210, -SDL_BUTTON_LEFT, 1},
        {1212, -SDL_BUTTON_LEFT, 0},
        {1220, -SDL_BUTTON_RIGHT, 0},
        {1240, SDL_SCANCODE_N, 1},
        {1242, SDL_SCANCODE_N, 0},
        /* The first two rounds now stop on static models. The renderer
           projects marks onto world surfaces, so test one shot into
           the ground after the range, then return to the same aim. */
        {1300, 0, 0, 0, 600},
        {1302, -SDL_BUTTON_LEFT, 1},
        {1304, -SDL_BUTTON_LEFT, 0},
        {1310, 0, 0, 0, -600},
    };
    /* A supplied recording owns every input after the mouse prompt. */
    if (!checkMark && tick > 1242) return 1;
    const Action *route = fixture ? throws : walk;
    unsigned count = (fixture ? sizeof(throws) : sizeof(walk)) / sizeof(Action);
    for (unsigned i = 0; i < count; ++i) {
        if (route[i].tick != tick) continue;
        SDL_Event event = {0};
        if (!route[i].key) {
            event.type = SDL_MOUSEMOTION;
            event.motion.xrel = route[i].dx;
            event.motion.yrel = route[i].dy;
        } else if (route[i].key < 0) {
            event.type = route[i].down ? SDL_MOUSEBUTTONDOWN : SDL_MOUSEBUTTONUP;
            event.button.button = -route[i].key;
        } else {
            event.type = route[i].down ? SDL_KEYDOWN : SDL_KEYUP;
            event.key.keysym.scancode = route[i].key;
        }
        event.window.windowID = UINT32_MAX;
        if (SDL_PushEvent(&event) != 1) return 0;
    }
    return 1;
}

/* A training trace is a sequence of button states and relative mouse
   movements. Feed the same SDL queue, never a world or script value. */
static int Training(const char **cursor, unsigned tick, int *capture)
{
    *capture = 0;
    static char held[17] = ".";
    static const char keys[] = "wasdxczefqrgh1234ynbvjl";
    static const int codes[] = {
        SDL_SCANCODE_W,SDL_SCANCODE_A,SDL_SCANCODE_S,SDL_SCANCODE_D,
        SDL_SCANCODE_SPACE,SDL_SCANCODE_C,SDL_SCANCODE_Z,SDL_SCANCODE_E,
        -SDL_BUTTON_LEFT,SDL_SCANCODE_Q,SDL_SCANCODE_R,SDL_SCANCODE_G,
        -SDL_BUTTON_RIGHT,SDL_SCANCODE_1,SDL_SCANCODE_2,SDL_SCANCODE_3,
        SDL_SCANCODE_4,SDL_SCANCODE_Y,SDL_SCANCODE_N,SDL_SCANCODE_B,
        SDL_SCANCODE_V,SDL_SCANCODE_F,SDL_SCANCODE_L};
    if (!**cursor) return 1;
    unsigned when;
    int x,y,bytes = 0;
    char next[17];
    if (sscanf(*cursor,"%u %d %d %16[a-z1-4.];%n",&when,&x,&y,next,&bytes) != 4 ||
        !bytes || when < tick) return 0;
    if (when > tick) return 1;
    *cursor += bytes;
    *capture = strchr(next,'p') != NULL;
    for (unsigned i = 0; i < sizeof(keys); ++i) {
        SDL_Event event = {0};
        if (!keys[i]) {
            event.type = SDL_MOUSEMOTION;
            event.motion.xrel = x;
            event.motion.yrel = y;
        } else {
            int down = strchr(next,keys[i]) != NULL;
            if (down == (strchr(held,keys[i]) != NULL)) continue;
            if (codes[i] < 0) {
                event.type = down ? SDL_MOUSEBUTTONDOWN : SDL_MOUSEBUTTONUP;
                event.button.button = -codes[i];
            } else {
                event.type = down ? SDL_KEYDOWN : SDL_KEYUP;
                event.key.keysym.scancode = codes[i];
            }
        }
        event.window.windowID = UINT32_MAX;
        if (SDL_PushEvent(&event) != 1) return 0;
    }
    strcpy(held,next);
    return 1;
}

/* Record the same input the player movement and script host consume.
   Restores run in a fresh process. Nothing is published until the shared
   checkpoint verifier accepts the entire reconstructed state. */
typedef struct {
    SpSave save;
    unsigned char settings[70];
    const char *home;
    int requested, committed, disabled, failed;
} Journal;

static int JournalStart(Journal *j, const char *map)
{
    const char *profile = SpPathEnv("COD2_CAMPAIGN_PROFILE");
    j->home = profile ? profile : SpPathEnv("COD2_CAMPAIGN_HOME");
    const char *slot = profile ? SpPathEnv("COD2_CAMPAIGN_READ_SLOT") : NULL;
    const char *resume = slot ? slot : profile ? profile : SpPathEnv("COD2_CAMPAIGN_RESUME");
    SpSave *s = &j->save;
    const char *selected = getenv("COD2_CAMPAIGN_SKILL");
    if (selected && (strlen(selected) != 1 || *selected < '0' || *selected > '3')) return 0;
    unsigned skill = selected ? (unsigned)(*selected-'0') : 1;
    if (!j->home || strlen(map) >= sizeof(s->map) ||
        fread(s->content,1,SP_CONTENT_BYTES,stdin) != SP_CONTENT_BYTES) return 0;
    strcpy(s->map,map);
    if (resume) {
        SpResult r = SpReadSave(resume,0,map,s->content,s);
        if (r == SP_OK && (slot || !profile || s->state.size)) r = SpCheckInputs(s);
        if (r != SP_OK || (profile ? !SpProfileProgress(&s->progress) : s->progress.size != 4) ||
            (skill = SpWord(s->progress.data)) > 3) {
            fprintf(stderr,"Cannot resume campaign. %s\n",SpMessage(r == SP_OK ? SP_DAMAGED : r));
            return 0;
        }
    } else SpNumber(&s->progress,skill);
    if (profile && fread(j->settings,1,sizeof(j->settings),stdin) != sizeof(j->settings)) return 0;
    if (profile && !SpFreezeDetail(s,getenv("COD2_CAMPAIGN_REDUCED"),SpBattleTable())) return 0;
    return SpConfigureSave(skill,profile ? j->settings : NULL,SpSavedDetail(&s->progress));
}

static void Publish(Journal *j, SpMission *m, SpPlayer *player)
{
    j->committed = 0;
    if (!j->requested) return;
    if (m->deferred == 1) {
        SpResult r = SpStageCheckpoint(&j->save,m,player);
        if (r != SP_OK) {
            SpSaveWarning(m->checkpointTick,0);
            j->failed = 1;
        }
        else j->committed = 2;
        fprintf(stderr,"Checkpoint tick %u %s\n",m->checkpointTick,
                r == SP_OK ? "staged" : SpMessage(r));
        return;
    }
    unsigned tick = j->save.stagedId == m->checkpointId && j->save.staged.size ?
                    SpWord(j->save.staged.data) : m->checkpointTick;
    SpResult r = SpFinishCheckpoint(j->home,&j->save,m,player,NULL);
    j->committed = r == SP_OK;
    if (j->committed) SpSaveNotice(m->world->host->state.tick);
    else {
        SpSaveWarning(m->checkpointTick,0);
        j->failed = 1;
    }
    fprintf(stderr,"Checkpoint tick %u %s\n",tick,
            r == SP_OK ? "saved" : SpMessage(r));
}

static int AdvanceScene(View *view)
{
    /* Preserve the original query numbering within the simulation. The
       input driver and renderer share the engine's other set of stamps. */
    SpHost *host = view->mission->world->host;
    if (host->state.paused) return 1;
    TraceCheckCount *counts = SpTraceCounts();
    view->presentation = *counts;
    *counts = view->simulation;
    view->cut = (view->mission->world->blockedButtons & SP_CAMERA_CUT) != 0;
    if (!SpAdvance(host,SP_TICK_MS,Move,DrawScene,view)) {
        *counts = view->presentation;
        return 0;
    }
    return !view->failed;
}

static int CheckpointRequest(View *view)
{
    int requested = SpCheckpointRequested();
    if (requested) SpClearTraceCounts(&view->simulation,&cm);
    return requested;
}

static int Restore(Journal *j, View *view, SpPlayer *player)
{
    SpMission *m = view->mission;
    SpPresentation *ui = &m->display;
    unsigned ticks = SpWord(j->save.state.data);
    view->restoring = 1;
    SpArmsReplaying(1);
    for (unsigned i = 1; i <= ticks; ++i) {
        SpLocalInput saved;
        if (SpReadInput(&j->save.inputs,i,&saved) != SP_OK ||
            (saved.committed && !j->requested) || saved.selected > m->inventory.count ||
            (saved.selected && !m->inventory.items[saved.selected].owned)) return 0;
        if (saved.committed == 2 && !SpCheckpointStaged()) return 0;
        if (saved.committed == 1) SpCheckpointCommitted();
        if (saved.reply) {
            int offset = !strcmp(ui->menu,"moscow_difficulty") ? 2 : 0;
            if (!*ui->menu || !SpMenuInput(ui,saved.reply-1+offset) || !*ui->reply) return 0;
        }
        m->inventory.selected = saved.selected;
        player->input = saved.input;
        memcpy(view->soundTicks,saved.soundTicks,sizeof(view->soundTicks));
        if (!AdvanceScene(view)) return 0;
        j->requested = CheckpointRequest(view);
    }
    SpResult r = SpVerifyCheckpoint(&j->save,m,player);
    if (r != SP_OK) {
        fprintf(stderr,"Checkpoint tick %u rejected. %s\n",ticks,SpMessage(r));
        return 0;
    }
    view->restoring = 0;
    SpArmsReplaying(0);
    j->committed = j->requested;
    view->resumed = 1;
    view->resumeTick = ticks;
    fprintf(stderr,"Checkpoint tick %u verified\n",ticks);
    return 1;
}

/* Only drain motion between commands. In particular a mouse button or
   menu reply belongs to exactly one tick, however many pictures it took. */
static void Look(View *view, const SDL_MouseMotionEvent *event)
{
    SpPresentation *ui = &view->mission->display;
    if (*ui->menu || view->mission->inventory.frozen || !SDL_GetRelativeMouseMode()) return;
    float scale = SpShockSensitivity(ui);
    float pitch = cl_sensitivity->current.value*m_pitch->current.value*scale;
    view->look[1] -= event->xrel * cl_sensitivity->current.value*m_yaw->current.value*scale;
    float start = remainderf(view->mission->world->host->state.viewAngles[0],360);
    float target = start+view->look[0]+event->yrel*pitch*(ui->inverted ? -1 : 1);
    view->look[0] = fminf(85,fmaxf(-85,target))-start;
}

static double Milliseconds(void)
{
    return (double)SDL_GetPerformanceCounter()*1000/SDL_GetPerformanceFrequency();
}

static int Input(SpPlayer *player, SpPresentation *ui, int check, Uint8 *keys, int *reply, View *view)
{
    SpInput *in = &player->input;
    /* Apply relative mouse motion to the view after the vehicle turn.
       The input journal records the resulting command for replay. */
    if (SpVehiclePassenger(player->scene)) {
        const float *angles = player->scene->host->state.viewAngles;
        in->pitch = angles[0];
        in->yaw = angles[1];
    }

    /* A mounted gun can slew from 359 degrees through 360. Use
       signed pitch before applying mouse limits and recording the
       command, including frames without a mouse event. */
    in->pitch = remainderf(in->pitch,360);
    if (!check) {
        /* Unseen motion stays pending, even when a slow draw spans several steps. */
        for (int j = 0; j < 2; ++j) {
            view->applied[j] = view->shown[j];
            view->look[j] -= view->shown[j];
            view->shown[j] = 0;
        }
        in->pitch = fminf(85,fmaxf(-85,in->pitch+view->applied[0]));
        in->yaw += view->applied[1];
    }
    SDL_Event event;
    int click = -1;
    if (!check && *ui->menu && SDL_GetRelativeMouseMode()) SDL_SetRelativeMouseMode(SDL_FALSE);
    while (SDL_PollEvent(&event)) {
        if (event.type == SDL_QUIT) return 0;
        int focusLost = event.type == SDL_WINDOWEVENT &&
                        event.window.event == SDL_WINDOWEVENT_FOCUS_LOST &&
                        (!check || event.window.windowID == UINT32_MAX);
        if (focusLost || (event.type == SDL_KEYDOWN && event.key.keysym.sym == SDLK_ESCAPE && !event.key.repeat)) {
            memset(keys,0,SP_KEY_STATE);
            return check && !focusLost ? 0 : 2;
        }
        if (!check && *ui->menu && event.type == SDL_MOUSEBUTTONDOWN && event.button.button == SDL_BUTTON_LEFT) {
            int w,h;
            SDL_GetWindowSize(sdl_gl_window,&w,&h);
            if (w && h) click = SpPromptHit(ui,event.button.x*640/w,event.button.y*480/h);
            continue;
        }
        if (event.type == SDL_KEYDOWN || event.type == SDL_KEYUP) {
            unsigned key = event.key.keysym.scancode;
            if (key < SDL_NUM_SCANCODES && (!check || event.key.windowID == UINT32_MAX))
                keys[key] = event.type == SDL_KEYDOWN;
        }
        if ((event.type == SDL_MOUSEBUTTONDOWN || event.type == SDL_MOUSEBUTTONUP) &&
            (!check || event.button.windowID == UINT32_MAX)) {
            unsigned button = event.button.button;
            if (button && button <= SP_MOUSE_BUTTONS)
                keys[SDL_NUM_SCANCODES+button-1] = event.type == SDL_MOUSEBUTTONDOWN;
        }
        if (event.type == SDL_MOUSEWHEEL && (!check || event.wheel.windowID == UINT32_MAX))
            SpChooseWeapon(-1);
        if (event.type == SDL_MOUSEMOTION && !check) Look(view,&event.motion);
        if (event.type == SDL_MOUSEMOTION && check && !*ui->menu && event.motion.windowID == UINT32_MAX) {
            /* Recorded input uses tenths of a degree, independent of
               the mouse and settings on the machine replaying it. */
            float scale = SpShockSensitivity(ui);
            float yaw = (check ? .1f : cl_sensitivity->current.value*m_yaw->current.value)*scale;
            float pitch = (check ? .1f : cl_sensitivity->current.value*m_pitch->current.value)*scale;
            in->yaw -= event.motion.xrel * yaw;
            in->pitch = fminf(85, fmaxf(-85, in->pitch + event.motion.yrel * (ui->inverted ? -pitch : pitch)));
        }
    }
    if (*ui->menu) {
        int key = keys[SDL_SCANCODE_Y] ? 0 : keys[SDL_SCANCODE_N] ? 1 : -1;
        for (int i = 0; i < 4; ++i)
            if (keys[SDL_SCANCODE_1+i]) key = i+2;
        if (click >= 0) key = click;
        if (!SpMenuInput(ui,key)) return 0;
        if (!check && *ui->reply) SDL_SetRelativeMouseMode(SDL_TRUE);
        if (*ui->reply) *reply = key < 2 ? key+1 : key-1;
        memset(keys+SDL_NUM_SCANCODES,0,SP_MOUSE_BUTTONS);
    }
    in->forward = (SpControlDown(keys,SP_KEY_FORWARD) - SpControlDown(keys,SP_KEY_BACK))*127;
    in->right = (SpControlDown(keys,SP_KEY_RIGHT) - SpControlDown(keys,SP_KEY_LEFT))*127;
    static const struct { SpControl action; unsigned mask; } buttons[] = {
        {SP_KEY_JUMP,0x400},{SP_KEY_CROUCH,0x200},{SP_KEY_PRONE,0x100},
        {SP_KEY_LEAN_LEFT,0x40},{SP_KEY_LEAN_RIGHT,0x80},{SP_KEY_MELEE,4},
        {SP_KEY_ATTACK,1},{SP_KEY_AIM,0x1000},{SP_KEY_RELOAD,0x10},
        {SP_KEY_FRAG,0x10000},{SP_KEY_SMOKE,0x20000},{SP_KEY_BINOCULARS,0x4000}
    };
    in->buttons = 0;
    for (unsigned i = 0; i < sizeof(buttons)/sizeof(*buttons); ++i)
        if (SpControlDown(keys,buttons[i].action)) in->buttons |= buttons[i].mask;
    if (!*ui->menu && SpControlDown(keys,SP_KEY_PRIMARY)) SpChooseWeapon(0);
    if (!*ui->menu && SpControlDown(keys,SP_KEY_SECONDARY)) SpChooseWeapon(1);
    in->use = SpControlDown(keys,SP_KEY_USE);
    return 1;
}

static void Opening(const SpMission *mission)
{
    const float *f = mission->fog;
    if (mission->cullDistance > 0)
        re.SetCullDist(mission->cullDistance);
    if (f[1] > f[0]) {
        re.SetFog(1, f[0], f[1], (int)lroundf(f[3]*255), (int)lroundf(f[4]*255),
                  (int)lroundf(f[5]*255), f[2]);
        re.SwitchFog(1, 0, (int)lroundf(f[6]*1000));
    }
}

/* Menu parsing still runs to interpret the player's training choices.
   The reader also asks the renderer for each decorative background. */
static MaterialHandle NoMaterial(const char *name, int flags, int track)
{
    (void)name;
    (void)flags;
    (void)track;
    return NULL;
}

int SpScene(int check, int headless)
{
    /* A disposable profile can read and write real controls. Other checks
       keep the default bindings for their recorded input. */
    SpControlsInit(check && !getenv("COD2_CAMPAIGN_SLOTS"));
    int menu = getenv("COD2_CAMPAIGN_MENU") != NULL;
    int managed = SpPathEnv("COD2_CAMPAIGN_PROFILE") != NULL;
    int session = check && managed && getenv("COD2_CAMPAIGN_SESSION");
    int credits = getenv("COD2_CAMPAIGN_CREDITS") != NULL;
    if ((menu || managed || credits) && !SpWindowRead()) return 1;
#ifdef SP_WINDOW_ICON
    /* Keep the native client's title, including its shader warning. */
    if (!headless && sdl_gl_window) WindowIcon(sdl_gl_window, check);
#endif
    if (menu) {
        if (!sdl_gl_window) return 1;
        SpOverlayInit();
        re.EndRegistration();
        int result = SpWindowMenu(NULL,check);
        SND_Shutdown();
        ShutdownRenderer();
        return result;
    }
    const char *map = getenv("COD2_CAMPAIGN_MAP");
    char path[96], script[80];
    if (!map || !*map || strlen(map) > 64 ||
        strspn(map, "abcdefghijklmnopqrstuvwxyz0123456789_-") != strlen(map))
        return 1;
    snprintf(script, sizeof(script), "maps/%s", map);
    snprintf(path, sizeof(path), "%s.d3dbsp", script);
    int checksum;
    SpPlayer player;
    View view = {.check = check, .record = check && getenv("COD2_CAMPAIGN_RECORD"),
                 .fixture = check && getenv("COD2_CAMPAIGN_LOADOUT")};
    if (SpVehicleCheck(check)) view.fixture = 1;
    unsigned end = view.fixture ? 220 : 1450;
    const char *input = check ? getenv("COD2_CAMPAIGN_TRAINING") : NULL;
    if (input && *input) {
        view.training = 1;
        const char *p = input;
        while (*p) {
            unsigned next;
            if (sscanf(p,"%u",&next) != 1 || next > 30000 || !(p = strchr(p,';'))) return 1;
            end = next+1;
            ++p;
        }
    }
    const char *limit = check ? getenv("COD2_CAMPAIGN_DRIVE") : NULL;
    if (limit) {
        char *tail;
        unsigned long ticks = strtoul(limit,&tail,10);
        if (!ticks || ticks > 72000 || *tail || view.fixture || (input && ticks < end)) return 2;
        end = (unsigned)ticks;
        view.driving = view.training = 1;
        view.mix = getenv("COD2_CAMPAIGN_DRIVE_SEED") != NULL;
        view.sparse = getenv("COD2_CAMPAIGN_SPARSE") != NULL;
    }
    int checkMark = check && !view.training && !view.fixture && !strcmp(map,"moscow");
    if (headless) {
        if (!view.driving || !SpDriveEvents()) return 1;
        /* Keep bones and collision in XModelLoad, without loading skins.
           The camera has the same field of view as the window check. */
        re.XModelAllowReadSurface = 0;
        re.RegisterMaterial = NoMaterial;
        cls.vidConfig.width = 1280;
        cls.vidConfig.height = 720;
        view.headless = 1;
    } else if (!sdl_gl_window) return 1;
    Com_LoadBsp(path);
    CM_LoadMap(path, &checksum);
    SpClearTraceCounts(SpTraceCounts(),&cm);
    CM_LinkWorld();
    extern const dheader_t *Com_GetBsp(int *, unsigned *);
    int bytes = 0;
    const dheader_t *bsp = Com_GetBsp(&bytes, NULL);
    if (bytes <= 0 || !SpCampaignActors(bsp, bytes, NavCollision))
        return 1;
    int briefing = !strncmp(map, "movie_", 6) || !strncmp(map, "slideshow_", 10);
    if (headless && briefing) return 2;
    Journal journal = {.disabled = briefing || view.fixture};
    int loading = managed && SpPathEnv("COD2_CAMPAIGN_READ_SLOT");
    if (!journal.disabled && !JournalStart(&journal,map)) return managed ? SP_MENU_LOAD_ERROR : 1;
    if (credits) journal.disabled = 1;
    SpSetLineTrace(SpLine);
    SpSetMaskedLine(SpLineMask);
    SpVehicleGroundProvider(VehicleTerrain);
    SpVehicleContactProvider(CallsVehicleContacts);
    SpVehiclePushProvider(VehiclePush);
    if (view.driving && getenv("COD2_CAMPAIGN_PROTECT_SQUAD")) {
        SpProtectTestSquad();
        fprintf(stderr,"Drive check: squad protected from weapon fire and blasts\n");
    }
    if (!check || getenv("COD2_CAMPAIGN_PLAY_ERRORS")) SpUsePlayErrors();
    SpMission *mission = SpMissionStart(script,SpContactBrush);
    if (!mission || !mission->world->start.generation)
        return 1;
    view.mission = mission;
    mission->note = SpAnimationNote;
    SpWorld *world = mission->world;
    SpHost *host = world->host;
    host->context = &player;
    view.simulation.partitions = SpAlloc(host,cm.partitionCount * sizeof(*view.simulation.partitions));
    view.simulation.edges = SpAlloc(host,cm.edgeCount * sizeof(*view.simulation.edges));
    view.simulation.verts = SpAlloc(host,cm.vertCount * sizeof(*view.simulation.verts));
    if (!view.simulation.partitions || !view.simulation.edges || !view.simulation.verts) return 1;
    const char *ray = check ? getenv("COD2_CAMPAIGN_SHOT_RAY") : NULL;
    if (ray) {
        vec3_t from, to, point = {0};
        trace_t hit = {0};
        if (sscanf(ray,"%f %f %f %f %f %f",from,from+1,from+2,to,to+1,to+2) != 6 ||
            !isfinite(NavDistance2(from,to))) return 2;
        SpTrace(world,&hit,from,to,point,point,0x2806831);
        fprintf(stderr,"Campaign shot ray %.3f of %.3f flags %#x contents %#x models %d\n",
                hit.fraction*sqrtf(NavDistance2(from,to)),sqrtf(NavDistance2(from,to)),
                hit.surfaceFlags,hit.contents,cm.numStaticModels);
    }
    Mantle_CreateAnims(Hunk_AllocXAnimServer);
    if (!headless) {
        re.LoadWorld(path, NULL);
        SpApplyGlow(Dvar_SetFloatByName);
    }
    Opening(mission);
    SpPlayerInit(&player, world);
    if (!headless) {
        view.numBrushes = cm.numSubModels;
        view.brushes = SpAlloc(host, view.numBrushes * sizeof(*view.brushes));
        if (!view.brushes) return 1;
        for (unsigned i = 1; i < view.numBrushes; i++)
            view.brushes[i] = re.RegisterInlineModel(i);
        SpOverlayInit();
    }
    if (!briefing && !SpArmsInit(mission))
        return 1;
    for (unsigned i = 1; i < host->count; ++i)
        if (!briefing && host->entities[i].visible && !SpSceneModel(mission,&host->entities[i].pose,NULL))
            return 1;
    if (!headless) re.FinishLoadingModels();
    Com_LoadSoundAliases(path, "all_sp", SASYS_CGAME);
    SpSetAliasLookup(HasAlias);
    if (!headless) re.EndRegistration();
    Com_UnloadBsp();
    fprintf(stderr, "Campaign ready: %s %dx%d, %u entities, %u triggers\n",
            path, cls.vidConfig.width, cls.vidConfig.height, host->count, world->triggers);
    if (briefing) {
        int result = SpBriefing(mission, check, check && getenv("COD2_CAMPAIGN_SKIP"));
        SpMissionFinish();
        SND_Shutdown();
        ShutdownRenderer();
        return result;
    }
    if (!journal.disabled) {
        SpSyncLinks(host);
        SpFrame *opening = SpFreeze(host);
        if (!opening) return 1;
        free(opening);
        /* Fresh play and replay start at the same tick-zero boundary. */
        SpClearTraceCounts(&view.simulation,&cm);
        journal.requested = SpCheckpointRequested();
        if (journal.save.state.size) {
            if (!Restore(&journal,&view,&player)) {
                fprintf(stderr,"Campaign resume could not reconstruct the checkpoint.\n");
                return managed ? SP_MENU_LOAD_ERROR : 1;
            }
            if (loading && SpPublish(journal.home,&journal.save) != SP_OK) {
                fprintf(stderr,"Could not make the verified save the current checkpoint.\n");
                return SP_MENU_LOAD_ERROR;
            }
            if (!view.training) end = host->state.tick + 100;
        } else Publish(&journal,mission,&player);
    }
    if (check && managed && !headless) {
        unsigned tick = host->state.tick;
        SDL_Event lost = {.window = {.type = SDL_WINDOWEVENT, .windowID = UINT32_MAX,
                                     .event = SDL_WINDOWEVENT_FOCUS_LOST}};
        Uint8 held[SP_KEY_STATE] = {[SDL_SCANCODE_W]=1};
        int reply = 0;
        if (!cl_sensitivity || !m_pitch || !m_yaw || SDL_PushEvent(&lost) != 1 ||
            Input(&player,&mission->display,1,held,&reply,&view) != 2 || held[SDL_SCANCODE_W] ||
            SpWindowMenu(&journal.save,1) != SP_MENU_RESUME || host->state.tick != tick) return 1;
        fprintf(stderr,"Campaign pause and resume checked at tick %u after focus loss, mouse %.5g %.5g\n",tick,
                cl_sensitivity->current.value*m_yaw->current.value,cl_sensitivity->current.value*m_pitch->current.value);
    }
    if (view.driving && (host->state.tick >= end || !SpDriveStart(SpCampaignGraph()))) return 2;
    if (!check && SDL_SetRelativeMouseMode(SDL_TRUE))
        fprintf(stderr, "Mouse capture failed: %s\n", SDL_GetError());
    Uint8 keys[SP_KEY_STATE] = {0};
    view.triple = check && !headless && getenv("COD2_CAMPAIGN_THREE_PICTURES") != NULL;
    if ((!check || view.triple) && !SpPictureInit(&view.pictures,host)) return 1;
    extern int SpFrameLimit(void);
    int frameLimit = SpFrameLimit();
    double interval = frameLimit ? 1000.0/frameLimit : 1;
    double last = Milliseconds(), nextPicture = last+SP_TICK_MS;
    int ok = 1;
    int logged = 0, result = 0;
    for (;;) {
        if (mission->stop && !logged) {
            fprintf(stderr, "Mission stopped at tick %u: %s\n", host->state.tick, mission->stop);
            logged = 1;
        }
        if (!check) {
            double now = Milliseconds(), elapsed = now-last;
            if (SDL_GetWindowFlags(sdl_gl_window) & (SDL_WINDOW_HIDDEN | SDL_WINDOW_MINIMIZED)) {
                SDL_PumpEvents();
                if (SDL_HasEvent(SDL_QUIT)) break;
                SDL_Delay(100);
                nextPicture = last = Milliseconds();
                continue;
            }
            if (elapsed < SP_TICK_MS) {
                double wake = last+SP_TICK_MS;
                if (view.pictures.ready) {
                    if (now >= nextPicture) {
                        SDL_Event motion;
                        SDL_PumpEvents();
                        while (SDL_PeepEvents(&motion,1,SDL_GETEVENT,SDL_MOUSEMOTION,SDL_MOUSEMOTION) > 0)
                            Look(&view,&motion.motion);
                        Picture(&view,(float)(elapsed/SP_TICK_MS));
                        if (view.failed) { ok = 0; break; }
                        nextPicture += interval;
                        if (nextPicture <= now) nextPicture = now+interval;
                        continue;
                    }
                    if (nextPicture < wake) wake = nextPicture;
                }
                SDL_Delay((Uint32)ceil(wake-now));
                continue;
            }
            last = elapsed > 200 ? now : last+SP_TICK_MS;
        }
        if (check && host->state.tick >= end && (!R_HasPendingScreenshot() || host->state.tick >= end+24))
            break;
        if (view.driving && (!input || !*input)) {
            char command[96];
            SpDriveInput(mission,&player,command,sizeof(command));
            const char *row = command;
            if (!Training(&row,host->state.tick,&view.capture)) { ok = 0; break; }
            if (host->state.tick && !(host->state.tick%400)) view.capture = 1;
            /* The next player command consumes the cut and publishes
               the new camera transform. Capture that first view. */
            if (mission->world->blockedButtons & SP_CAMERA_CUT) {
                fprintf(stderr,"Camera cut %u\n",host->state.tick);
                if (!R_HasPendingScreenshot()) view.capture = 1;
            }
        } else if (check && ((!view.resumed && !Replay(host->state.tick,view.fixture,checkMark)) ||
                             (view.training && !Training(&input,host->state.tick,&view.capture)))) {
            ok = 0;
            break;
        }
        int reply = 0;
        int inputResult = Input(&player, &mission->display, check, keys, &reply, &view);
        if (!inputResult) break;
        if (inputResult == 2) {
            result = SpMissionMenu(mission->display.skill,&journal.save,0,NULL,0);
            if (result != SP_MENU_RESUME) break;
            result = 0;
            last = Milliseconds();
            nextPicture = last;
            memset(view.look,0,sizeof(view.look));
            memset(view.shown,0,sizeof(view.shown));
            continue;
        }
        SpVehicleControls(&player);
        SpLocalInput saved = {.input = player.input, .selected = mission->inventory.selected,
                              .reply = reply, .committed = journal.committed};
        memset(view.soundTicks,0,sizeof(view.soundTicks));
        if (check && host->state.tick%10 == 0)
            fprintf(stderr,"State %u forward %d locked %d disabled %d weapon %d current %d aim %d reload %d\n",
                    host->state.tick,player.input.forward,mission->inventory.frozen,mission->inventory.disabled,
                    mission->inventory.selected,mission->inventory.current,mission->inventory.aiming,mission->inventory.reloading);
        view.list = SpControlDown(keys,SP_KEY_OBJECTIVES);
        if (!AdvanceScene(&view)) {
            ok = 0;
            break;
        }
        /* Stop before publishing another checkpoint. Replay in a new
           process, using only the last confirmed, living input prefix. */
        if (!briefing && !view.fixture && (world->bodies[0].dead || SpMissionOutcome() < 0)) {
            fprintf(stderr,"Campaign restart at tick %u (%s)\n",host->state.tick,
                    world->bodies[0].dead ? "player died" : "mission failed");
            if (managed && (!check || (session && !headless))) {
                result = SpMissionMenu(mission->display.skill,&journal.save,1,SpFailureReason(),check);
                end = host->state.tick;
            } else result = SP_MENU_RETRY;
            break;
        }
        if (!briefing && !view.fixture && (SpMissionOutcome() > 0 || mission->display.transition)) {
            const char *next = SpMissionOutcome() > 0 ? SpMissionDestination() : mission->display.nextMap;
            fprintf(stderr,"Campaign transition at tick %u to %s\n",host->state.tick,next);
            if (SpMissionAward(0)) {
                FILE *out = SpRunFile("awards.txt");
                if (!out) ok = 0;
                else {
                    const char *award;
                    for (unsigned i = 0; (award = SpMissionAward(i)); ++i)
                        if (fprintf(out,"%s\n",award) < 0) ok = 0;
                    if (fclose(out)) ok = 0;
                }
            }
            if (!check || session) {
                if (credits || (managed && !SpMissionOutcome() && strcmp(map,"credits")))
                    result = SP_MENU_RETURN;
                else if (managed || (*next && strcmp(next,"-")))
                    result = SpWindowNext(next,mission->display.skill);
            }
            end = host->state.tick;
            break;
        }
        if (!journal.disabled) {
            memcpy(saved.soundTicks,view.soundTicks,sizeof(saved.soundTicks));
            SpResult r = SpRecordInput(&journal.save.inputs,host->state.tick,&saved);
            if (r != SP_OK) {
                fprintf(stderr,"Campaign recording suspended. %s\n",SpMessage(r));
                SpSaveWarning(host->state.tick,1);
                journal.disabled = 1;
                if (check) ok = 0;
                continue;
            }
            journal.requested = CheckpointRequest(&view);
            Publish(&journal,mission,&player);
        }
    }
    if (view.driving)
        fprintf(stderr,"Drive end %u outcome %d blocked %u\n",host->state.tick,SpMissionOutcome(),mission->blocked);
    if (check && view.training && (mission->stop || mission->blocked)) {
        fprintf(stderr,"Campaign trace interrupted: %s\n",
                mission->stop ? mission->stop : mission->firstBlocked);
        ok = 0;
    }
    if (check && journal.failed) ok = 0;
    if (check && result == 20 && !session) ok = 0;
    SpDiscard(&journal.save);
    if (check && !(session && (result == 20 || result == 21)) &&
        (host->state.tick < end || R_HasPendingScreenshot())) ok = 0;
    if (check && !view.resumed && !view.fixture && !view.training && (view.distance < 30 || !view.steps ||
                  fabsf(host->state.viewAngles[1] + 159) > .05f ||
                  fabsf(host->state.viewAngles[0] + .4f) > .05f))
        ok = 0;
    if (check && !view.driving && !view.resumed && !strcmp(map,"moscow") && !SpArmsCheck(view.fixture)) ok = 0;
    if (!check)
        SDL_SetRelativeMouseMode(SDL_FALSE);
    if (!SpVehicleProof(world)) ok = 0;
    SpMissionFinish();
    SND_Shutdown();
    if (!headless) ShutdownRenderer();
    return ok ? result : 1;
}
