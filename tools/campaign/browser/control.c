/* Supply the native menu, journal and script streams to a fresh client for
   each stage. The profile is authoritative for unlocks, never the page. */
#include "progress.h"
#include "window_menu.h"
#include <emscripten.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { CHOICES = 27 };
static const char home[] = "/campaign";
static SpOrder order;
static SpProgress progress = {.skill = 1};
static unsigned char identity[SP_CONTENT_BYTES], prompts[10];
static unsigned pages[SP_STAGES], choices[CHOICES];
static int present, credits;

static int Find(const char *name)
{
    for (unsigned i = 0; i < SP_STAGES; ++i)
        if (!strcmp(order.stages[i].name, name)) return i;
    return -1;
}

static int Catalogue(FILE *in)
{
    char line[256];
    if (!fgets(line,sizeof(line),in) || strcmp(line,"SPCATALOG 1\n") ||
        fread(identity,1,sizeof(identity),in) != sizeof(identity) ||
        fread(prompts,1,sizeof(prompts),in) != sizeof(prompts)) return 0;
    for (unsigned i = 0; i < SP_STAGES; ++i) {
        SpStage *s = &order.stages[i];
        if (!fgets(line,sizeof(line),in) ||
            sscanf(line,"%47[a-z0-9_-] %u %u %u %u",s->name,&s->chapter,&s->level,
                   &s->requires,pages+i) != 5 || pages[i] > 10 || s->level > 5 ||
            (i < SP_VICTORY && !pages[i])) return 0;
    }
    return SpOrderValid(&order);
}

static int Manifest(FILE *in, FILE *out)
{
    char line[256], name[48];
    fprintf(out,"%d %u %d\n",present && !progress.finished,progress.skill,CHOICES);
    for (int i = 0; i < 33; ++i) {
        if (!fgets(line,sizeof(line),in)) return 0;
        fputs(line,out);
    }
    for (int i = 0; i < CHOICES; ++i) {
        int n = 0;
        unsigned page;
        if (!fgets(line,sizeof(line),in) ||
            sscanf(line,"%47[a-z0-9_-] %u %n",name,&page,&n) != 2 || !n) return 0;
        int index = Find(name);
        if (index < 0 || !page || pages[index] != page) return 0;
        choices[i] = index;
        fprintf(out,"%u %d %s",page,SpUnlocked(&order,&progress,index),line+n);
    }
    return 1;
}

/* Same page order and rank representation as progress.settings. */
static void Settings(FILE *out)
{
    unsigned char chapters[10] = {0}, levels[50], best[10];
    memset(levels,'0',sizeof(levels));
    memset(best,5,sizeof(best));
    for (unsigned i = 0; i < SP_VICTORY; ++i) {
        unsigned level = order.stages[i].level, page = pages[i]-1;
        if (!level) continue;
        levels[5*page+level-1] += progress.best[i];
        if (SpUnlocked(&order,&progress,i)) chapters[page] = level;
        if (best[page] > progress.best[i]) best[page] = progress.best[i];
    }
    for (int i = 0; i < 10; ++i)
        if (best[i] && best[i] <= 4) chapters[i] = best[i]+9;
    fwrite(chapters,1,sizeof(chapters),out);
    fwrite(levels,1,sizeof(levels),out);
    fwrite(prompts,1,sizeof(prompts),out);
}

static int Payload(FILE *in, FILE *out, unsigned stage)
{
    char line[48], block[65536];
    for (unsigned i = 0; i < SP_STAGES; ++i) {
        unsigned bytes;
        if (!fgets(line,sizeof(line),in) || sscanf(line,"%u",&bytes) != 1 ||
            !bytes || bytes > 64*1024*1024) return 0;
        if (i != stage) {
            if (fseek(in,bytes,SEEK_CUR)) return 0;
            continue;
        }
        while (bytes) {
            size_t n = bytes < sizeof(block) ? bytes : sizeof(block);
            if (fread(block,1,n,in) != n || fwrite(block,1,n,out) != n) return 0;
            bytes -= n;
        }
    }
    size_t n;
    while ((n = fread(block,1,sizeof(block),in)))
        if (fwrite(block,1,n,out) != n) return 0;
    return feof(in) && !ferror(in);
}

static int Checked(SpResult result)
{
    if (result == SP_OK) return 1;
    fprintf(stderr,"Campaign profile: %s\n",SpMessage(result));
    return 0;
}

static int StoreProgress(void)
{
    return Checked(SpStoreProgress(home,&order,identity,&progress));
}

static int Prepare(const char *request, int check)
{
    FILE *in = fopen("/install/catalogue","rb");
    FILE *out = fopen("/input","wb");
    if (!in || !out || !Catalogue(in)) return 0;
    SpSave save = {0};
    SpResult r = SpReadSave(home,0,NULL,identity,&save);
    if (r != SP_MISSING) {
        if (!Checked(r) || !Checked(SpDecodeProgress(&order,&save,&progress))) return 0;
        present = 1;
        fprintf(stderr,"Campaign profile %s skill %u tick %u\n",save.map,progress.skill,
                save.state.size >= 4 ? SpWord(save.state.data) : 0);
        SpDiscard(&save);
    }
    if (!Manifest(in,out)) return 0;
    if (!strcmp(request,"menu")) {
        setenv("COD2_CAMPAIGN_MENU","1",1);
    } else {
        credits = !strcmp(request,"credits");
        int direct = check && !strncmp(request,"test ",5);
        int stage = direct ? Find(request+5) : credits ? SP_CREDITS : (int)progress.stage;
        if (stage < 0 || (!direct && !credits && (strcmp(request,"continue") || !present || progress.finished)))
            return 0;
        const char *map = order.stages[stage].name;
        char skill[] = {'0'+(credits || direct ? 1 : progress.skill),0};
        setenv("COD2_CAMPAIGN_MAP",map,1);
        setenv("COD2_CAMPAIGN_SKILL",skill,1);
        if (credits) setenv("COD2_CAMPAIGN_CREDITS","1",1);
        else if (!direct) setenv("COD2_CAMPAIGN_PROFILE",home,1);
        if (direct && fseek(out,0,SEEK_SET)) return 0;
        if (strncmp(map,"movie_",6) && strncmp(map,"slideshow_",10)) {
            fwrite(identity,1,sizeof(identity),out);
            if (!credits && !direct) Settings(out);
        }
        if (!Payload(in,out,stage)) return 0;
    }
    fclose(in);
    return !ferror(out) && !fclose(out) && freopen("/input","rb",stdin);
}

static int ReadLine(const char *file, char *line)
{
    FILE *f = fopen(file,"rb");
    if (!f) return 0;
    int ok = fgets(line,128,f) != NULL;
    fclose(f);
    line[strcspn(line,"\r\n")] = 0;
    return ok;
}

static const char *Next(int code)
{
    char line[128] = {0}, target[48], extra;
    unsigned skill, index;
    switch (code) {
    case SP_MENU_SELECT:
        if (!ReadLine("selection",line)) return NULL;
        if (!strcmp(line,"credits")) return "credits";
        if (!strcmp(line,"continue")) return present && !progress.finished ? "continue" : NULL;
        if (sscanf(line,"new %u%c",&skill,&extra) == 1) index = 0;
        else if (sscanf(line,"select %u %u%c",&index,&skill,&extra) == 2 && index < CHOICES)
            index = choices[index];
        else return NULL;
        if (!SpChoose(&order,&progress,index,skill)) return NULL;
        break;
    case 21:
        if (credits) return "menu";
        if (!ReadLine("next-stage",line) || sscanf(line,"%47[a-z0-9_-] %u%c",target,&skill,&extra) != 2 ||
            skill > 3) return NULL;
        progress.skill = skill;
        if (!SpNext(&order,&progress,getenv("COD2_CAMPAIGN_MAP"))) return NULL;
        if (strcmp(target,"-") && strcmp(target,order.stages[progress.stage].name) &&
            !(progress.stage == SP_VICTORY && !strcmp(target,"credits")) &&
            !(progress.finished && !strcmp(target,"training"))) return NULL;
        break;
    case SP_MENU_RESTART:
        if (credits) return "credits";
        if (!present || progress.finished) return NULL;
        break;
    case 20: return credits ? "credits" : "continue";
    case SP_MENU_RETURN: return "menu";
    case 0: return "done";
    default: return NULL;
    }
    if (!StoreProgress()) return NULL;
    return progress.finished ? "menu" : "continue";
}

extern int SpClient(const char *, const char *, int);
int SpBrowserClient(int check)
{
    const char *request = getenv("SP_REQUEST");
    int code = 2;
    if (request && Prepare(request,check))
        code = SpClient("/install","/run",check);
    const char *next = Next(code);
    MAIN_THREAD_EM_ASM({ Module['finished']($0, $1 ? UTF8ToString($1) : null); },code,next);
    return next ? 0 : 1;
}
