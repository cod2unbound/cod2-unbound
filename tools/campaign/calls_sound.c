/* The offline worker has no mixer. Resolve sound names against the map's
   alias banks and schedule awaited PCM cues from their local headers. */
#include "probe.h"
#include "mission.h"
#include "calls_sound.h"
#include <strings.h>

extern const char *Scr_GetString(unsigned);
extern float Scr_GetFloat(unsigned);

typedef struct { char name[128]; unsigned ticks; } Cue;
static Cue cues[32768];
static unsigned count;
static int bank, included;
static SpMission *level;

int CallsSoundData(char *line, const char *map)
{
    if (!strncmp(line,"bank ",5)) {
        char *spec = line+5;
        spec[strcspn(spec,"\r\n")] = 0;
        int exclude = *spec == '!';
        included = !*spec || !strcmp(spec,"all_sp") || exclude;
        char *save = NULL;
        for (char *word = strtok_r(spec," ",&save); word; word = strtok_r(NULL," ",&save))
            if (!strcasecmp(word+(*word == '!'),map)) included = !exclude;
        bank = 1;
        return 1;
    }
    if (strncmp(line,"alias ",6)) return 0;
    Cue cue;
    char extra;
    if (!bank || sscanf(line+6,"%127s %u %c",cue.name,&cue.ticks,&extra) != 2 ||
        cue.ticks > 72000 || count == sizeof(cues)/sizeof(*cues))
        Failure("sound-bank",count);
    if (included) cues[count++] = cue;
    return 1;
}

static const Cue *Find(const char *name)
{
    for (unsigned i = 0; i < count; ++i)
        if (!strcasecmp(cues[i].name,name)) return cues+i;
    return NULL;
}

static int Known(const char *name) { return Find(name) != NULL; }

void CallsSoundStart(SpMission *mission)
{
    level = mission;
    if (bank) SpSetAliasLookup(Known);
}

int CallsSoundStep(SpMission *mission)
{
    if (!bank) return 1;
    SpHost *host = mission->world->host;
    for (int i = 0; i < SP_SOUNDS; ++i) {
        SpSound *sound = mission->display.sounds+i;
        if (!sound->source.generation || sound->due) continue;
        if (!*sound->notify || !SpResolve(host,sound->source)) {
            *sound = (SpSound){0};
            continue;
        }
        const Cue *cue = Find(sound->alias);
        if (!cue || !cue->ticks) {
            fprintf(stderr,"No duration for awaited sound %s\n",sound->alias);
            return 0;
        }
        sound->due = host->state.tick-1 + cue->ticks;
    }
    return 1;
}

/* Repeated writes change a persistent emitter, not a series of one-shots.
   Keep the source generation so a reused entity never inherits its loop. */
void CallsBlend(scr_entref_t ref)
{
    SpHost *h = level->world->host;
    if (ref.classnum || ref.entnum >= h->count) Failure("blend-source",ref.entnum);
    SpId source = h->entities[ref.entnum].pose.id;
    if (!SpResolve(h,source)) Failure("blend-source",ref.entnum);
    const char *a = Scr_GetString(0), *b = Scr_GetString(1);
    float amount = Scr_GetFloat(2);
    SpBlend *slot = NULL;
    if (!*a || !*b || strlen(a) >= sizeof(slot->low) || strlen(b) >= sizeof(slot->high) ||
        !isfinite(amount)) Failure("sound-blend",ref.entnum);
    for (int i = 0; i < SP_BLENDS; ++i) {
        SpBlend *item = level->display.blends+i;
        if (item->source.generation == source.generation) {
            slot = item;
            break;
        }
        if (!slot && !SpResolve(h,item->source)) slot = item;
    }
    if (!slot) Failure("blend-limit",SP_BLENDS);
    slot->source = source;
    strcpy(slot->low,a);
    strcpy(slot->high,b);
    slot->amount = fmaxf(0,fminf(1,amount));
}
