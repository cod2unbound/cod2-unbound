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

void CallsNotesStart(SpMission *mission)
{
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
