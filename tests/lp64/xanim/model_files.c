/* See model_files.py. Loads model and animation files through the production
 * loaders, then reads the result the way the game does. */
#include "common_types.h"
#include "imports.h"
#include <ctype.h>
#include <signal.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

extern XModel *XModelLoad(const char *name, Alloc_t Alloc, Alloc_t AllocColl);
extern XAnimParts *XAnimLoadFile(const char *name, Alloc_t Alloc);
extern void DObjGetHierarchyBits(DObj *obj, int boneIndex, int *partBits);

#define OUTSIDE(what)                              \
    do {                                           \
        fprintf(stderr, "OUTSIDE: %s\n", what);    \
        _exit(3);                                  \
    } while (0)

/* ---- the files: built ones in memory, or a folder ---- */

typedef struct { char name[64]; unsigned char data[8 << 20]; int size; } File;
static File built[8];
static int builtCount;
static const char *folder;
static int openFiles;

int FS_ReadFile(const char *name, void **buffer)
{
    openFiles++;
    /* One folder, or several with ":" between them, the first one first. */
    for (const char *from = folder; from; from = strchr(from, ':') ? strchr(from, ':') + 1 : NULL) {
        char path[1024];
        struct stat info;
        int length = (int)strcspn(from, ":");
        snprintf(path, sizeof path, "%.*s/%s", length, from, name);
        for (char *p = path + length; *p; ++p) *p = *p == '\\' ? '/' : tolower((unsigned char)*p);
        FILE *f = fopen(path, "rb");
        if (f && !fstat(fileno(f), &info) && S_ISREG(info.st_mode)) {
            char *data = malloc(info.st_size + 1);
            int size = (int)fread(data, 1, info.st_size, f);
            fclose(f);
            data[size] = '\0';
            *buffer = data;
            return size;
        }
        if (f) fclose(f);
    }
    for (int i = 0; !folder && i < builtCount; ++i)
        if (!strcmp(built[i].name, name)) {
            char *data = malloc(built[i].size + 1); /* the engine adds one zero byte */
            memcpy(data, built[i].data, built[i].size);
            data[built[i].size] = '\0';
            *buffer = data;
            return built[i].size;
        }
    openFiles--;
    *buffer = NULL;
    return -1;
}
void FS_FreeFile(void *buffer) { openFiles--; free(buffer); }

/* ---- the engine services around the loaders ---- */

refexport_t re;
struct XModelDefault g_default;
static vec3_t zeroOrigin;
void *imp_vec3_origin = zeroOrigin;
static int quiet;
void Com_Printf(const char *format, ...)
{
    va_list list;
    if (quiet) return;
    va_start(list, format);
    vprintf(format, list);
    va_end(list);
}
int Com_sprintf(char *to, int size, const char *format, ...)
{
    va_list list;
    va_start(list, format);
    int n = vsnprintf(to, size, format, list);
    va_end(list);
    return n >= size ? -1 : n;
}
static int heldStrings;
static char duplicateParts[2048]; /* the list DObjCreateDuplicateParts keeps as a string */
unsigned int SL_GetStringOfLen(const char *text, unsigned int user, unsigned int size, int type)
{
    unsigned int hash = 5381;
    if (type == 12) { memcpy(duplicateParts, text, size); return 0x8002; }
    for (unsigned int i = 0; i < size; ++i) hash = hash * 33 + (unsigned char)text[i];
    heldStrings++;
    return (hash & 0xfffe) + 1;
}
unsigned int SL_GetString_(const char *text, unsigned int user, int type)
{
    return SL_GetStringOfLen(text, user, strlen(text) + 1, type);
}
const char *SL_ConvertToString(unsigned int name)
{
    static const char none[32];
    return name == 0x8002 ? duplicateParts : none;
}
void SL_RemoveRefToString(unsigned int name)
{
    if (!name) OUTSIDE("string 0 released");
    heldStrings--;
}
trXSkin_t *R_LoadXSkins(const XModel *model) { return NULL; }
void QuatMultiply(const float *a, const float *b, float *out)
{
    float r[4];
    r[0] = a[0] * b[3] + a[3] * b[0] + a[2] * b[1] - a[1] * b[2];
    r[1] = a[1] * b[3] - a[2] * b[0] + a[3] * b[1] + a[0] * b[2];
    r[2] = a[2] * b[3] + a[1] * b[0] - a[0] * b[1] + a[3] * b[2];
    r[3] = a[3] * b[3] - a[0] * b[0] - a[1] * b[1] - a[2] * b[2];
    memcpy(out, r, sizeof r);
}

static struct { int type; char name[64]; void *data; } cache[64];
static int cached;
void *Hunk_FindDataForFile(int type, const char *name)
{
    for (int i = 0; i < cached; ++i)
        if (cache[i].type == type && !strcasecmp(cache[i].name, name)) return cache[i].data;
    return NULL;
}
const char *Hunk_SetDataForFile(int type, const char *name, void *data, Alloc_t alloc)
{
    if (cached == 64) abort();
    cache[cached].type = type;
    cache[cached].data = data;
    snprintf(cache[cached].name, 64, "%s", name);
    return cache[cached++].name;
}

/* Blocks of exactly the size asked for, or, for the digest, in one known range. */
static struct { unsigned char *at; int size; } blocks[65536];
static int blockCount;
static unsigned char *arena, *arenaNext;
#define ARENA ((size_t)1 << 30)
static void *Alloc(int size)
{
    if (size < 0) OUTSIDE("a block of negative size");
    unsigned char *at;
    if (arena) {
        at = arenaNext;
        arenaNext += ((size_t)size + 31) & ~(size_t)15;
        if (arenaNext > arena + ARENA) abort();
    } else
        at = calloc(1, size ? size : 1);
    if (blockCount < 65536) { blocks[blockCount].at = at; blocks[blockCount++].size = size; }
    return at;
}

/* ---- read what was loaded, as the game does ---- */

static volatile unsigned int sink;
static void Touch(const void *at, size_t size) { for (size_t i = 0; i < size; ++i) sink += ((const unsigned char *)at)[i]; }

/* The walk from every bone up to the root, in one model or in one worn by another. */
static void WalkBones(const XModel *wearer, const XModel *model)
{
    DObj obj = {0};
    int bits[4];
    if (wearer) obj.models[obj.numModels++] = (XModel *)wearer;
    obj.models[obj.numModels++] = (XModel *)model;
    memset(obj.modelParents, 0xff, sizeof obj.modelParents);
    for (int i = 0; i < obj.numModels; ++i) obj.numBones += ((const XModelParts *)obj.models[i]->parts)->numBones;
    alarm(2); /* a walk that never ends */
    for (int bone = 0; bone < obj.numBones; ++bone) DObjGetHierarchyBits(&obj, bone, bits);
    alarm(0);
}

static int highestBone;
static void UseModel(const XModel *model)
{
    const XModelParts *parts = (const XModelParts *)model->parts;
    int bones = parts->numBones, roots = parts->numRootBones;
    if (bones < 1 || bones > 127 || roots < 0 || roots > bones) OUTSIDE("bone count");
    Touch(parts->skel.mat, bones * sizeof(DObjAnimMat));
    Touch(model->boneInfo, bones * sizeof(XBoneInfo));
    Touch(parts->hierarchy->names, bones * 2);
    for (int i = 0; i < bones - roots; ++i) {
        int step = parts->hierarchy->parentList[i];
        if (step > roots + i) OUTSIDE("a bone's parent");
    }
    WalkBones(NULL, model);
    for (int i = 0; i < bones; ++i)
        if (parts->partClassification[i] >= 19) OUTSIDE("a bone's hit group");
    for (int i = 0; i < model->numCollSurfs; ++i) {
        const XModelCollSurf *surf = &model->collSurfs[i];
        if (surf->boneIdx < 0 || surf->boneIdx >= bones) OUTSIDE("a collision part's bone");
        Touch(surf->collTris, surf->numCollTris * sizeof(XModelCollTri));
    }
    highestBone = -1;
    for (int lod = 0; lod < model->numLods; ++lod) {
        const XModelSurfs *surfs = model->lodInfo[lod].surfs;
        Touch(model->lodInfo[lod].surfNames, model->lodInfo[lod].numsurfs * 2);
        if (!surfs) continue;
        for (int i = 0; i < 128; ++i)
            if ((((const unsigned int *)surfs->partBits)[i >> 5] >> (i & 31)) & 1) highestBone = i > highestBone ? i : highestBone;
        for (int i = 0; i < model->lodInfo[lod].numsurfs; ++i) {
            const XSurface *surf = ((XSurface *const *)surfs->surfs)[i];
            const unsigned short *index = (const unsigned short *)surf->triIndices;
            /* XSurfaceGetTris copies at least one pair; the draw buffers hold 5450 vertices. */
            if (surf->vertCount < 1 || surf->vertCount > 5450 || surf->triCount < 1) OUTSIDE("a surface's counts");
            Touch(surf->verts, surf->vertCount * 64);
            for (int j = 0; j < surf->triCount * 3; ++j)
                if (index[j] >= surf->vertCount) OUTSIDE("a triangle's vertex");
        }
    }
    if (highestBone >= bones) OUTSIDE("a surface's bone");
}

static void UseFrames(const void *indices, const void *frames, int size, int frameSize, int frameCount)
{
    if (size < frameCount) Touch(indices, (size + 1) * (frameCount > 255 ? 2 : 1));
    Touch(frames, (size_t)(size + 1) * frameSize);
}

static void UseAnim(const XAnimParts *anim)
{
    int frames = anim->numframes;
    if (anim->boneCount < 0 || anim->boneCount > 128) OUTSIDE("an animation's bone count");
    for (int i = 0; i < anim->boneCount; ++i) {
        const XAnimPartQuat *quat = anim->parts[i].quat;
        const XAnimPartTrans *trans = anim->parts[i].trans;
        int simple = (anim->simpleQuatBits[i >> 3] >> (i & 7)) & 1;
        Touch(&anim->names[i], 2);
        if (quat && quat->size)
            UseFrames(&quat->u.frames.indices, quat->u.frames.u.frames, quat->size, simple ? 4 : 8, frames);
        if (trans && trans->size) UseFrames(&trans->u.frames.indices, trans->u.frames.frames, trans->size, 12, frames);
    }
    if (anim->deltaPart) {
        const XAnimDeltaPartQuat *quat = anim->deltaPart->quat;
        const XAnimDeltaPartTrans *trans = anim->deltaPart->trans;
        if (quat && quat->size) UseFrames(&quat->u.frames.indices, quat->u.frames.frames, quat->size, 4, frames);
        if (trans && trans->size) UseFrames(&trans->u.frames.indices, trans->u.frames.frames, trans->size, 12, frames);
    }
    if (!anim->notifyCount) OUTSIDE("the end note");
    Touch(anim->notify, anim->notifyCount * sizeof(XAnimNotifyInfo));
}

/* ---- the digest: every loaded byte, pointers as block and place ---- */

static unsigned long long Digest(void)
{
    unsigned long long hash = 1469598103934665603ULL;
#define MIX(value) (hash = (hash ^ (unsigned long long)(value)) * 1099511628211ULL)
    for (int b = 0; b < blockCount; ++b) {
        int size = blocks[b].size;
        /* The list of surfaces may end in a null entry; it is not data. */
        for (int i = 0; i < cached; ++i)
            if (cache[i].type == 2 && cache[i].data == blocks[b].at)
                while (size >= 8 + (int)sizeof(XModelSurfs) && !*(void **)(blocks[b].at + size - 8)) size -= 8;
        for (int i = 0; i < size; i += 8) {
            unsigned long long word = 0;
            memcpy(&word, blocks[b].at + i, size - i < 8 ? size - i : 8);
            if (word >= (size_t)arena && word < (size_t)arena + ARENA) {
                int low = 0, high = blockCount - 1;
                while (low < high) {
                    int middle = (low + high + 1) / 2;
                    if ((size_t)blocks[middle].at <= word) low = middle; else high = middle - 1;
                }
                MIX(low);
                word -= (size_t)blocks[low].at;
            }
            MIX(word);
        }
    }
    return hash;
}

/* ---- the built files ---- */

typedef struct {
    int version, flags, collSurfs, collTris, collBone, lodSurfs, collLod;
    int partsVersion, children, roots, parent, group, chain, wearer;
    int surfsVersion, fileSurfs, verts, tris, bone, blendRoom, blends, vertBone, blendBone, index;
    int animVersion, frames, animBones, animFlags, simple, quats, trans, deltaQuats, deltaTrans, notes, order;
} Spec;
static const Spec whole = {
    .version = 20, .collSurfs = 1, .collTris = 1, .collBone = 2, .lodSurfs = 2, .partsVersion = 20, .children = 2, .roots = 1,
    .surfsVersion = 20, .fileSurfs = 2, .verts = 3, .tris = 1, .bone = 2,
    .animVersion = 14, .frames = 10, .animBones = 2, .animFlags = 2, .quats = 3, .trans = 3, .deltaQuats = 3, .deltaTrans = 3, .notes = 1,
};

static File *out;
static int lodCountAt;
static void Put(const void *data, int size)
{
    if (out->size + size > (int)sizeof out->data) abort();
    memcpy(out->data + out->size, data, size);
    out->size += size;
}
static void P1(int v) { unsigned char c = v; Put(&c, 1); }
static void P2(int v) { short s = v; Put(&s, 2); }
static void P4(int v) { Put(&v, 4); }
static void PF(int count) { float f = 0.5f; while (count-- > 0) Put(&f, 4); }
static void PS(const char *text) { Put(text, strlen(text) + 1); }
static void Begin(const char *name)
{
    out = &built[builtCount++];
    out->size = 0;
    snprintf(out->name, sizeof out->name, "%s", name);
}
static void Frames(const Spec *s, int count, int size)
{
    P2(count);
    if (count > 1 && count < s->frames) for (int i = 0; i < count; ++i) P1(s->order ? 200 - i : i * 4);
    for (int i = 0; i < count; ++i) for (int j = 0; j < size; j += 2) P2(100 + i);
}
static void Build(const Spec *s)
{
    int bones = s->children + s->roots;
    builtCount = 0;
    Begin("xmodel/m");
    P2(s->version); P1(s->flags); PF(6);
    PF(1); PS("lod0"); PF(1); PS("lod1"); PF(1); PS(""); PF(1); PS("");
    P4(s->collLod); P4(s->collSurfs);
    for (int i = 0; i < s->collSurfs; ++i) { P4(s->collTris); PF(12 * s->collTris); PF(6); P4(s->collBone); P4(1); P4(0); }
    for (int lod = 0; lod < 2; ++lod) { if (!lod) lodCountAt = out->size; P2(s->lodSurfs); for (int i = 0; i < s->lodSurfs; ++i) PS("mat"); }
    PF(6 * (bones > 0 ? bones : 0));

    Begin("xmodelparts/lod0");
    P2(s->partsVersion); P2(s->children); P2(s->roots);
    for (int i = 0; i < s->children; ++i) { P1(s->chain ? s->roots + i - 1 : s->parent); PF(3); P2(10); P2(20); P2(30); }
    for (int i = 0; i < bones; ++i) PS(s->wearer ? "other" : i ? "bone" : "tag_origin");
    for (int i = 0; i < bones; ++i) P1(s->group);

    for (int lod = 0; lod < 2; ++lod) {
        Begin(lod ? "xmodelsurfs/lod1" : "xmodelsurfs/lod0");
        P2(s->surfsVersion); P2(s->fileSurfs);
        for (int i = 0; i < s->fileSurfs; ++i) {
            P1(0); P2(s->verts); P2(s->tris); P2(i ? s->bone : -1);
            if (!i) P2(s->blendRoom);
            for (int v = 0; v < s->verts; ++v) {
                PF(12);
                if (!i) { P1(s->blends); P2(s->vertBone); }
                PF(3);
                if (!i && s->blends) { P1(1); for (int b = 0; b < s->blends; ++b) { P2(s->blendBone); PF(3); P2(9); } }
            }
            for (int t = 0; t < 3 * s->tris; ++t) P2(t == 1 ? s->index : 0);
        }
    }

    Begin("xanim/a");
    P2(s->animVersion); P2(s->frames); P2(s->animBones); P1(s->animFlags); P2(30);
    if (s->animFlags & 2) { Frames(s, s->deltaQuats, 2); Frames(s, s->deltaTrans, 12); }
    for (int i = 0; s->animBones && i < 2 * ((s->animBones - 1) / 8 + 1); ++i) P1(s->simple);
    for (int i = 0; i < s->animBones; ++i) PS("bone");
    for (int i = 0; i < s->animBones; ++i) { Frames(s, s->quats, s->simple ? 2 : 6); Frames(s, s->trans, 12); }
    P1(s->notes);
    for (int i = 0; i < s->notes; ++i) { PS("n"); P2(3); }
}

/* ---- running one load in its own process ---- */

enum { REFUSED, LOADED, LEAK, BROKEN, ENDLESS };
static const char *const words[] = { "refused", "loaded", "left something open", "BROKE", "NEVER ENDED" };

static int Run(int anim)
{
    int status;
    fflush(NULL);
    pid_t child = fork();
    if (!child) {
        if (!freopen("/dev/null", "w", stdout) || !freopen("/dev/null", "w", stderr)) _exit(4);
        heldStrings = openFiles = cached = 0;
        const void *data = anim ? (const void *)XAnimLoadFile("a", Alloc) : XModelLoad("m", Alloc, Alloc);
        if (openFiles) _exit(LEAK);
        if (!data) _exit(REFUSED);
        if (anim) UseAnim(data); else UseModel(data);
        _exit(LOADED);
    }
    waitpid(child, &status, 0);
    if (WIFSIGNALED(status) && WTERMSIG(status) == SIGALRM) return ENDLESS;
    return WIFEXITED(status) && WEXITSTATUS(status) <= LEAK ? WEXITSTATUS(status) : BROKEN;
}

static int failures, count;
static void Expect(const char *what, int anim, int wanted)
{
    int got = Run(anim);
    ++count;
    if (got == wanted) return;
    ++failures;
    printf("FAIL %s: %s, wanted %s\n", what, words[got], words[wanted]);
}

static void Cases(void)
{
#define M(what, wanted, ...) do { Spec s = whole; __VA_ARGS__; Build(&s); Expect(what, 0, wanted); } while (0)
/* The same, with the built bytes changed afterwards. */
#define B(what, anim, ...) do { Spec s = whole; Build(&s); __VA_ARGS__; Expect(what, anim, REFUSED); } while (0)
#define A(what, wanted, ...) do { Spec s = whole; __VA_ARGS__; Build(&s); Expect(what, 1, wanted); } while (0)
    M("a whole model", LOADED, (void)0);
    M("a whole model with blended vertices", LOADED, s.blends = 2; s.blendRoom = 6; s.blendBone = 1);
    M("an even count of triangles", LOADED, s.tris = 2);
    M("the most vertices the game has room for", LOADED, s.verts = 5450);
    M("an unused collision level", LOADED, s.collLod = 99);
    M("model: -1 surfaces", REFUSED, s.lodSurfs = -1);
    B("model: 30000 surfaces", 0, *(short *)(built[0].data + lodCountAt) = 30000);
    M("model: collision on bone 3 of 3", REFUSED, s.collBone = 3);
    M("model: collision on bone -1", REFUSED, s.collBone = -1);
    M("parts: -1 children", REFUSED, s.children = -1; s.roots = 4);
    M("parts: -1 roots", REFUSED, s.children = 4; s.roots = -1);
    B("parts: counts that wrap", 0, *(short *)(built[1].data + 2) = 32767; *(short *)(built[1].data + 4) = 32767);
    M("parts: 128 bones", REFUSED, s.children = 0; s.roots = 128; s.collSurfs = 0; s.lodSurfs = s.fileSurfs = 0);
    M("parts: no bones", REFUSED, s.children = s.roots = 0; s.collSurfs = 0);
    M("parts: a bone that is its own parent", REFUSED, s.children = 1; s.parent = 1; s.collBone = s.bone = 1);
    M("parts: a parent after the bone", REFUSED, s.parent = 3);
    M("parts: a parent far outside", REFUSED, s.parent = 200);
    M("surfaces: 1 in the file, 2 in the model", REFUSED, s.fileSurfs = 1);
    M("surfaces: 40000 vertices", REFUSED, s.verts = 40000);
    M("surfaces: 5451 vertices", REFUSED, s.verts = 5451);
    M("surfaces: no triangles", REFUSED, s.tris = 0);
    M("surfaces: 40000 triangles", REFUSED, s.tris = 40000);
    M("surfaces: 32767 triangles", REFUSED, s.tris = 32767);
    M("surfaces: more blends than room", REFUSED, s.blends = 2; s.blendRoom = 5);
    M("surfaces: -7 blends", REFUSED, s.blendRoom = -7);
    M("surfaces: whole surface on bone -2", REFUSED, s.bone = -2);
    M("surfaces: whole surface on bone 200", REFUSED, s.bone = 200);
    M("surfaces: whole surface on bone 3 of 3", REFUSED, s.bone = 3);
    M("surfaces: vertex on bone -1", REFUSED, s.vertBone = -1);
    M("surfaces: vertex on bone 128", REFUSED, s.vertBone = 128);
    M("surfaces: blend on bone 128", REFUSED, s.blends = 2; s.blendRoom = 6; s.blendBone = 128);
    M("surfaces: a triangle past the vertices", REFUSED, s.index = 3);
    /* A hit group the game has no entry for: the model stays. */
    M("parts: hit group 19", LOADED, s.group = 19);
    M("parts: hit group 255", LOADED, s.group = 255);
    {
        /* Two models share a surface file, and the second one asks for more. */
        Spec s = whole;
        Build(&s);
        int status;
        fflush(NULL);
        pid_t child = fork();
        if (!child) {
            if (!freopen("/dev/null", "w", stdout) || !freopen("/dev/null", "w", stderr)) _exit(4);
            if (!XModelLoad("m", Alloc, Alloc)) _exit(4);
            s.lodSurfs = 3;
            Build(&s);
            const XModel *second = XModelLoad("m", Alloc, Alloc);
            if (second) UseModel(second);
            _exit(second ? LOADED : REFUSED);
        }
        waitpid(child, &status, 0);
        ++count;
        if (!WIFEXITED(status) || WEXITSTATUS(status) != REFUSED) {
            ++failures;
            printf("FAIL shared surfaces: 2 in the file, 3 in the second model\n");
        }
    }

    {
        /* Two bones of one name, the second hanging on the first, in a model worn by another. */
        Spec s = whole;
        int status;
        fflush(NULL);
        pid_t child = fork();
        if (!child) {
            if (!freopen("/dev/null", "w", stdout) || !freopen("/dev/null", "w", stderr)) _exit(4);
            s.wearer = 1;
            Build(&s);
            const XModel *wearer = XModelLoad("m", Alloc, Alloc);
            cached = 0;
            s.wearer = 0;
            s.chain = 1;
            Build(&s);
            const XModel *model = XModelLoad("m", Alloc, Alloc);
            if (!wearer || !model) _exit(4);
            WalkBones(wearer, model);
            _exit(LOADED);
        }
        waitpid(child, &status, 0);
        ++count;
        if (!WIFEXITED(status) || WEXITSTATUS(status) != LOADED) {
            ++failures;
            printf("FAIL two bones of one name: %s\n", WIFSIGNALED(status) && WTERMSIG(status) == SIGALRM ? words[ENDLESS] : words[BROKEN]);
        }
    }

    A("a whole animation", LOADED, (void)0);
    A("a whole looping animation", LOADED, s.animFlags = 3; s.quats = s.trans = s.deltaQuats = s.deltaTrans = 11);
    A("simple turns", LOADED, s.simple = 0xff);
    A("one frame each", LOADED, s.quats = s.trans = s.deltaQuats = s.deltaTrans = 1);
    A("nothing moves", LOADED, s.quats = s.trans = s.deltaQuats = s.deltaTrans = 0);
    A("frames out of order", LOADED, s.order = 1);
    A("no bones", LOADED, s.animBones = 0);
    A("128 bones", LOADED, s.animBones = 128; s.quats = s.trans = 0);
    A("254 notes", LOADED, s.notes = 254);
    A("animation: 129 bones", REFUSED, s.animBones = 129; s.quats = s.trans = 0);
    B("animation: 40000 bones", 1, *(short *)(built[4].data + 4) = (short)40000);
    A("animation: 255 notes", REFUSED, s.notes = 255);
    A("animation: 0 frames, 3 keys", REFUSED, s.frames = 0; s.deltaQuats = s.deltaTrans = 0);
    A("animation: 0 frames, 3 path keys", REFUSED, s.frames = 0; s.quats = s.trans = 0);
    B("animation: 65535 looping frames, 3 keys", 1, *(short *)(built[4].data + 2) = -1; built[4].data[6] = 3);
    A("animation: 0 frames, nothing moves", LOADED, s.frames = 0; s.quats = s.trans = s.deltaQuats = s.deltaTrans = 0);

    /* Every file, cut at every byte. */
    static const char *const names[] = { "model", "parts", "surfaces", "far surfaces", "animation" };
    for (int variant = 0; variant < 2; ++variant) {
        Spec s = whole;
        if (variant) { s.blends = 2; s.blendRoom = 6; s.simple = 0xff; s.animFlags = 3; }
        for (int file = 0; file < 5; ++file) {
            Build(&s);
            int size = built[file].size, bad = 0, first = -1;
            for (int cut = 0; cut < size; ++cut) {
                built[file].size = cut;
                if (Run(file == 4) != REFUSED && !bad++) first = cut;
            }
            ++count;
            if (bad) { ++failures; printf("FAIL %s file cut short: %d of %d lengths, first %d\n", names[file], bad, size, first); }
        }
    }
}

/* Every model or animation named on standard input, from a folder. */
static int Folder(int digest)
{
    char line[256];
    if (digest) {
        /* The same place in every run; low addresses look like animation keys. */
        void *wanted = (void *)0x5a5a40000000;
        arena = mmap(wanted, ARENA, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANON | MAP_NORESERVE, -1, 0);
        if (arena != wanted) return 2;
        arenaNext = arena;
    }
    quiet = 1;
    while (fgets(line, sizeof line, stdin)) {
        int status;
        line[strcspn(line, "\n")] = '\0';
        int anim = !strncmp(line, "xanim/", 6);
        const char *name = strchr(line, '/') + 1;
        fflush(NULL);
        pid_t child = fork();
        if (!child) {
            const void *data = anim ? (const void *)XAnimLoadFile(name, Alloc) : XModelLoad(name, Alloc, Alloc);
            if (!data) { printf("%s refused\n", line); fflush(NULL); _exit(0); }
            unsigned long long hash = digest ? Digest() : 0;
            if (digest) printf("%s loaded %016llx\n", line, hash);
            if (!digest) {
                if (anim) UseAnim(data); else UseModel(data);
                printf("%s loaded\n", line);
            }
            fflush(NULL);
            _exit(0);
        }
        waitpid(child, &status, 0);
        if (!WIFEXITED(status) || WEXITSTATUS(status)) printf("%s BROKE\n", line);
    }
    return 0;
}

int main(int argc, char **argv)
{
    re.XModelAllowReadSurface = 1;
    if (argc == 3) {
        folder = argv[2];
        return Folder(!strcmp(argv[1], "digest"));
    }
    Cases();
    printf("model and animation files: %d of %d\n", count - failures, count);
    return failures != 0;
}
