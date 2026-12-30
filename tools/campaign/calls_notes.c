/* Clip events are immutable catalogue data. Playback cursors live on
   the existing saved motion and face tracks. */
#include "probe.h"
#include "mission.h"
#include "calls_notes.h"
#include <strings.h>

typedef struct {
    const char *name;
    unsigned count;
    struct { const char *name; float fraction; } *events;
} SpNoteTrack;

static SpNoteTrack tracks[16384];
static unsigned used;
static size_t bytes;
extern void *Z_MallocInternal(int);

void CallsReadNotes(const SpClip *clip, unsigned size)
{
    if (!size || size > 65536 || used >= 16384 || (bytes += size) > (16u<<20))
        Failure("event-size",size);
    unsigned char *p = Z_MallocInternal(size), *end = p+size;
    if (fread(p,1,size,stdin) != size || *p == 255) Failure("event-data",size);
    SpNoteTrack *track = tracks+used++;
    track->name = clip->name;
    track->count = *p++;
    if (track->count)
        track->events = Z_MallocInternal(track->count*sizeof(*track->events));
    for (unsigned i = 0; i < track->count; ++i) {
        const unsigned char *nul = memchr(p,0,end-p);
        if (!nul || end-nul < 3 || nul-p > 255) Failure("event-name",i);
        unsigned frame = nul[1]+256u*nul[2];
        if (frame > clip->frames) Failure("event-time",frame);
        track->events[i].name = (const char *)p;
        track->events[i].fraction = clip->frames ? (float)frame/clip->frames : 0;
        p += nul-p+3;
    }
    if (p != end) Failure("event-length",size);
}

static const char *Note(const char *clip, unsigned index, float *fraction)
{
    for (unsigned i = 0; i < used; ++i) {
        const SpNoteTrack *track = tracks+i;
        if (track->name != clip && strcasecmp(track->name,clip)) continue;
        if (index > track->count) return NULL;
        if (index == track->count) {
            *fraction = 1;
            return "end";
        }
        *fraction = track->events[index].fraction;
        return track->events[index].name;
    }
    return NULL;
}

static SpHost *clockHost;
void CallsNotesStart(SpMission *mission)
{
    clockHost = mission->world->host;
    mission->camera = CallsCameraPose;
    if (used) mission->note = Note;
}

extern void Scr_GetVector(unsigned, float *), Scr_AddVector(const float *);
extern void AnglesToAxis(const float *,vec3_t *);

/* Return one cycle of displacement in the requested world orientation.
   The first key may itself be translated and turned. */
void CallsCycleOffset(void)
{
    vec3_t angles, axis[3], origin[3], delta = {0}, local = {0};
    Scr_GetVector(0,angles);
    const SpClip *clip = MissionClip(1);
    AnglesToAxis((vec3_t){0,clip->start[3],0},origin);
    AnglesToAxis(angles,axis);
    for (int j = 0; j < 3; ++j)
        for (int k = 0; k < 3; ++k)
            local[j] += (clip->finish[k]-clip->start[k])*origin[j][k];
    for (int j = 0; j < 3; ++j)
        for (int k = 0; k < 3; ++k)
            delta[k] += local[j]*axis[j][k];
    Scr_AddVector(delta);
}

/* The VM stores a function parameter as a program offset in this 64-bit
   host. Enter it as an entity thread so waits and endons keep their self. */
void CallsCustomAnim(scr_entref_t ref)
{
    extern scrVmPub_t scrVmPub;
    extern scr_thread_t Scr_ExecEntThreadNum(int,int,scr_func_t,unsigned);
    extern void Scr_FreeThread(int);
    if (scrVmPub.outparamcount != 1 || scrVmPub.top->type != 9)
        Failure("animcustom-function",ref.entnum);
#ifdef SCR_CODEPOS_ENC
    scr_func_t entry = scrVmPub.top->u.codePosValue;
#else
    extern scrVarPub_t scrVarPub;
    scr_func_t entry = scrVmPub.top->u.codePosValue - scrVarPub.programBuffer;
#endif
    Scr_FreeThread(Scr_ExecEntThreadNum(ref.entnum,ref.classnum,entry,0));
}

int CallsDirection(SpCastMember *a, const char *node, float weight)
{
    static const char *names[] = {"combat_directions","combat_up","combat_straight","combat_down"};
    static const char *looks[] = {"scripted","scripted_look_left","scripted_look_right"};
    for (unsigned i = 0; i < 3; ++i) {
        if (strcmp(node,looks[i])) continue;
        if (!(weight >= 0 && weight <= 1)) Failure("look-weight",i);
        if (a->scripted && a->straight && a->down) a->directions[i+1] = weight;
        return 1;
    }
    for (unsigned i = 0; i < 4; ++i) {
        if (strcmp(node,names[i])) continue;
        if (!(weight >= 0 && weight <= 1)) Failure("aim-weight",i);
        a->directions[i] = weight;
        return 1;
    }
    return 0;
}

/* The three synchronous leaves share a prefix and only the first one
   owns a notify. Do not lose that track when the other two start. */
int CallsCompanion(SpCastMember *a, const char *clip)
{
    /* anim_look starts the two leaves on the same tick. The flagged
       left leaf owns the face notes. Neither replaces the body motion. */
    const char *left = a->face.animation;
    if (a->scripted && left && a->face.notify && strlen(left) > 5) {
        size_t n = strlen(left)-5;
        if (!strcmp(left+n,"_left") && !strncmp(clip,left,n) && !strcmp(clip+n,"_right")) {
            a->straight = left;
            a->down = clip;
            a->directions[0] = a->directions[1] = 1;
            a->directions[2] = a->directions[3] = 0;
            return 1;
        }
    }
    const char *up = a->motion.animation;
    if (!up || !a->motion.notify || !a->directions[0]) return 0;
    const char *suffix = strrchr(up,'_');
    if (!suffix || strcmp(suffix,"_up") || strncmp(up,clip,suffix-up)) return 0;
    if (!strcmp(clip+(suffix-up),"_straight")) a->straight = clip;
    else if (!strcmp(clip+(suffix-up),"_down")) a->down = clip;
    else return 0;
    return 1;
}

/* The camera joint supplies the rotation and translation. Its child
   locates the player's feet relative to the moving camera. */
typedef struct {
    const SpClip *clip;
    float (*samples)[10];
} CameraTrack;
static CameraTrack cameras[32];
static unsigned cameraCount;

void CallsReadCamera(const SpClip *clip, unsigned frames)
{
    if (cameraCount >= 32 || !frames || frames > 4096 || frames != clip->frames+1)
        Failure("camera-length",frames);
    CameraTrack *c = cameras+cameraCount++;
    c->clip = clip;
    c->samples = Z_MallocInternal(frames*sizeof(*c->samples));
    for (unsigned i = 0; i < frames; ++i) {
        float *p = c->samples[i];
        for (int j = 0; j < 10; ++j)
            if (scanf("%f",p+j) != 1 || !isfinite(p[j])) Failure("camera-sample",i);
        float norm = p[0]*p[0]+p[1]*p[1]+p[2]*p[2]+p[3]*p[3];
        if (getchar() != '\n' || !(norm > .99f && norm < 1.01f)) Failure("camera-axis",i);
    }
}

int CallsCameraClip(const char *name)
{
    for (unsigned i = 0; name && i < cameraCount; ++i)
        if (!strcmp(cameras[i].clip->name,name)) return i+1;
    return 0;
}

int CallsCameraPose(const SpCastMember *a, const char *tag, float (*out)[3])
{
    extern void QuatToAxis(const float *,vec3_t *);
    int n = CallsCameraClip(a->motion.animation);
    if (!n || !clockHost || strcasecmp(tag,"tag_guy_feet")) return 0;
    const vec3_t *view = MissionFindTag(a->body,"tag_view_cam");
    const vec3_t *feet = MissionFindTag(a->body,tag);
    if (!view || !feet) return 0;
    CameraTrack *c = cameras+n-1;
    const SpTrack *track = &a->motion;
    unsigned age = clockHost->state.tick-track->began;
    float time = age*(SP_TICK_MS*.001f)*track->rate*c->clip->rate;
    if (!track->rate && track->duration) time = (float)track->began/track->duration*c->clip->frames;
    float phase = fminf(c->clip->frames,time);
    unsigned lo = (unsigned)phase, hi = lo < c->clip->frames ? lo+1 : lo;
    float p[10];
    for (int j = 0; j < 10; ++j) {
        float x = c->samples[lo][j];
        p[j] = x+(phase-lo)*(c->samples[hi][j]-x);
    }
    QuatToAxis(p,out);
    for (int j = 0; j < 3; ++j) {
        out[3][j] = view[3][j]+p[4+j];
        for (int k = 0; k < 3; ++k)
            out[3][j] += out[k][j]*(feet[3][k]-view[3][k]+p[7+k]);
    }
    return 1;
}

/* Let a thread woken by one actor subscribe to another actor's end on
   the same tick. Resume only after the sending track has been updated,
   since a listener can replace the clip or delete the entity. */
void CallsTickTracks(SpHost *h, unsigned i, SpCastMember *a,
                     void (*advance)(SpHost *,unsigned,SpCastMember *,SpTrack *))
{
    extern void Scr_RunCurrentThreads(void);
    SpTrack *tracks[] = {&a->motion,&a->face};
    for (int j = 0; j < 2; ++j) {
        SpTrack *t = tracks[j];
        if (!t->duration || !t->rate) continue;
        int ended = t->notify && h->state.tick-t->began >= t->duration;
        advance(h,i,a,t);
        if (ended) {
            Scr_RunCurrentThreads();
            if (!SpResolve(h,a->id)) break;
        }
    }
}
