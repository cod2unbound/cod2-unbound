/* FxBoltFrame_Acquire (src/PC/EffectsCore/FxPrimitives.c, whole file) with the
 * real effects memory (FxMemMgr.c, whole file) and the production path that
 * starts an effect bolted to a bone. With the effects memory full, the
 * original wrote the new frame's fields through the failed allocation and the
 * game crashed. The caller already treats "no frame" as "do not start this
 * effect", as it does for an entity without that bone. */
#include "common_types.h"
#include "PC/EffectsCore/fx_memory.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

extern void FxMem_Init(void);
extern const FxBoltFramePtr FxBoltFrame_Acquire(const FxBoltInfo *bolt);
extern void FxBoltFrame_Release(const FxBoltFrame *frame);

static int failures;

#define CHECK(expr)                                                        \
    do {                                                                   \
        if (!(expr)) {                                                     \
            fprintf(stderr, "%s:%d: failed: %s\n", __FILE__, __LINE__, #expr); \
            ++failures;                                                    \
        }                                                                  \
    } while (0)

enum { PARTICLES = 64 * 55 };

byte *__ZN11FxBoltFrame12g_mFrameListE;
static int warnings, started;
static void *particles[PARTICLES + 1];
static clientActive_t client;
static clientActive_t *clientPtr = &client;
void *imp_cl = &clientPtr;

void Com_DPrintf(const char *format, ...)
{
    CHECK(!strcmp(format, "^1Out of effects memory!\n"));
    ++warnings;
}
Bool FX_GetBoneOrientation(const FxBoltInfo *bolt, orientation_t *orient)
{
    (void)bolt;
    memset(orient, 0, sizeof(*orient));
    return 1;
}
void AxisCopy(vec3_t *in, vec3_t *out) { memcpy(out, in, sizeof(vec3_t) * 3); }

extern const orientation_t *FxBoltFrame_GetOrientation(const FxBoltFrame *frame);
extern float flrand(float min, float max);
extern void RotatePointAroundVector(vec_t *dst, const vec_t *dir, const vec_t *point, float degrees);
extern void Vec3Cross(const vec_t *a, const vec_t *b, vec_t *out);
#define DECLARE_ADD(name) extern void name(EffectPrimitive *, vec3_t *, const vec_t *, int, int)
DECLARE_ADD(FX_AddLine);
DECLARE_ADD(FX_AddTail);
DECLARE_ADD(FX_AddCylinder);
DECLARE_ADD(FX_AddEmitter);
DECLARE_ADD(FX_AddDecal);
DECLARE_ADD(FX_AddOrientedParticle);
DECLARE_ADD(FX_AddFxRunner);
DECLARE_ADD(FX_AddLight);
DECLARE_ADD(FX_AddCameraShake);
DECLARE_ADD(FX_AddFlash);
DECLARE_ADD(FX_AddCloud);
static void FX_AddParticle(EffectPrimitive *prim, vec3_t *ax, const vec_t *origin, int late, int index)
{
    (void)ax; (void)origin; (void)late; (void)index;
    CHECK(prim->boltFrame.value && prim->boltFrame.value->refCount == 1);
    ++started;
}
#include "fx_memory_source.h"

static int frames(void)
{
    int count = 0;
    for (byte *frame = __ZN11FxBoltFrame12g_mFrameListE; frame;
         frame = *(byte **)&((FxBoltFrame *)frame)->next)
        ++count;
    return count;
}

int main(void)
{
    const FxBoltInfo bolt = {.dobjHandle = 3, .boneIndex = 4};
    const FxBoltInfo other = {.dobjHandle = 5, .boneIndex = 6};
    PrimitiveTemplate primitive = {.mType = 1, .mAttributeFlags = 2};
    EffectTemplate effect = {.mPrimitiveCount = 1};
    vec3_t origin = {10, 20, 30};
    vec3_t axis[3] = {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}};
    FxBoltFrame *first;
    int count = 0;

    effect.mPrimitives[0] = &primitive;
    FxMem_Init();

    /* Memory to spare: a frame is made, shared by a second user, and given back. */
    first = FxBoltFrame_Acquire(&bolt).value;
    CHECK(first && first->refCount == 1 && first->mBolt.dobjHandle == 3 && first->mBolt.boneIndex == 4);
    CHECK(FxBoltFrame_Acquire(&bolt).value == first && first->refCount == 2 && frames() == 1);
    FxBoltFrame_Release(first);
    FxBoltFrame_Release(first);
    CHECK(frames() == 0);
    FxScheduler_CreateEffect(NULL, &effect, &primitive, &bolt, origin, (MediaHandles *(*)[4])axis, 0, 0);
    CHECK(started == 1 && frames() == 0 && !warnings);

    /* Smoke and sparks take every block. */
    FxMem_Init();
    while (count <= PARTICLES && (particles[count] = FxMem_Alloc(FX_MEMORY_Particle)))
        ++count;
    CHECK(count == PARTICLES && warnings == 1);

    CHECK(!FxBoltFrame_Acquire(&bolt).value);
    CHECK(warnings == 2 && frames() == 0);
    started = 0;
    FxScheduler_CreateEffect(NULL, &effect, &primitive, &bolt, origin, (MediaHandles *(*)[4])axis, 0, 0);
    CHECK(!started && warnings == 3 && frames() == 0);

    /* Memory comes back when effects end: the next bolted effect starts. */
    while (count)
        FxMem_Free(particles[--count]);
    first = FxBoltFrame_Acquire(&bolt).value;
    CHECK(first && first->refCount == 1 && !*(byte **)&first->next);
    CHECK(FxBoltFrame_Acquire(&other).value != first && frames() == 2);
    FxScheduler_CreateEffect(NULL, &effect, &primitive, &(FxBoltInfo){7, 8}, origin,
                             (MediaHandles *(*)[4])axis, 0, 0);
    CHECK(started == 1 && warnings == 3 && frames() == 2);

    if (failures)
        return 1;
    puts("fx_memory: a bolted effect with the effects memory full is left out, and starts again once there is room");
    return 0;
}
