#include "PC/universal/com_math.c"
#include <assert.h>
#include <pthread.h>
#include "com_random.h"
#include "crt_vectors.h"

static void *ThreadSequence(void *unused)
{
    (void)unused;
    assert(Com_CrtRand() == 41);
    assert(Com_CrtRand() == 18467);
    Com_CrtSrand(0);
    assert(Com_CrtRand() == 38);
    return NULL;
}

static void CheckCrt(void)
{
    assert(Com_CrtRand() == 41); /* Default per-thread seed, before any seed call. */
    pthread_t thread;
    assert(pthread_create(&thread, NULL, ThreadSequence, NULL) == 0);
    assert(pthread_join(thread, NULL) == 0);
    assert(Com_CrtRand() == 18467); /* Child seeding must not alter this stream. */
    for (unsigned int i = 0; i < sizeof(crtVectors)/sizeof(crtVectors[0]); ++i) {
        Com_CrtSrand(crtVectors[i].seed);
        for (int j = 0; j < 16; ++j) assert(Com_CrtRand() == crtVectors[i].draws[j]);
        Com_CrtSrand(crtVectors[i].seed);
        for (int j = 0; j < 16; ++j) assert(randomf() == crtVectors[i].draws[j] / 32768.0f);
        Com_CrtSrand(crtVectors[i].seed);
        for (int j = 0; j < 16; ++j) assert(crandom() == crtVectors[i].draws[j] / 16384.0f - 1.0f);
    }
#if defined(__EMSCRIPTEN__)
    for (unsigned int i = 0; i < sizeof(crtVectors)/sizeof(crtVectors[0]); ++i) {
        unsigned int seed = crtVectors[i].seed;
        srand(seed);
        int expectedLibcDraw = rand();
        srand(seed + 1u);
        Com_CrtSrand(seed + 1u);
        Com_WebSeedRandom(seed);
        assert(rand() == expectedLibcDraw);
        assert(Com_CrtRand() == crtVectors[i].draws[0]);
    }
#endif
    Com_CrtSrand(1);
    Rand_Init(17);
    (void)irand(0, 1000);
    assert(Com_CrtRand() == 41);
    Rand_Init(1);
    Com_CrtSrand(0);
    assert(Com_CrtRand() == 38);
    assert(irand(0, 32768) == 20);
#if defined(COD2_CODX) && COD2_CODX
    assert(Cod2x_CrtRand() == 41);
    Com_CrtSrand(99);
    (void)Com_CrtRand();
    assert(Cod2x_CrtRand() == 18467);
    assert(Cod2x_CrtRandomf() == 6334 / 32767.0f);
#endif
}
int main(void)
{
    CheckCrt();
    Rand_Init(1);
    for (int i=0; i<10000; ++i) {
        int index=irand(0,17);
        float unit=flrand(-1,1);
        if (index<0 || index>=17 || unit < -1 || unit >= 1) {
            fprintf(stderr,"random range violated: index=%d float=%f\n",index,unit);
            return 1;
        }
    }
    Rand_Init(1);
    assert(irand(0,32768)==20);
    assert(irand(0,32768)==25617);
    puts("Windows CRT seed vectors, TLS/stream isolation and bounded legacy generator: PASS");
}
