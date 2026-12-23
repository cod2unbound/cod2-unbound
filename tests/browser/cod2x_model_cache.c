/* A cached model surface that is in no list yet is left alone; a listed one moves to the front.
 * Run with emcc -O2 -UNDEBUG -DWEB_BUILD=1 -DCOD2_CODX=1 -w -Isrc -Isrc/headers -Isrc/web/seams -I.
 * tests/browser/cod2x_model_cache.c -sERROR_ON_UNDEFINED_SYMBOLS=0 -o cache.js && node cache.js */
#include "PC/gfx_d3d/r_staticmodelcache.c"
#include <assert.h>
#include <stdio.h>

static GfxBackEndData frame;
GfxBackEndData *frontEndDataOut = &frame;

static void link(static_model_tree_t *tree)
{
    static_model_tree_list_t *head = (static_model_tree_list_t *)&s_cache.usedlist;
    tree->usedlist.prev = head->prev;
    tree->usedlist.next = (intptr_t)head;
    ((static_model_tree_list_t *)head->prev)->next = (intptr_t)&tree->usedlist;
    head->prev = (intptr_t)&tree->usedlist;
}

int main(void)
{
    s_cache.usedlist.next = s_cache.usedlist.prev = (intptr_t)&s_cache.usedlist;
    link(&s_cache.trees[0]);
    link(&s_cache.trees[1]);
    frame.frameCount = 9;

    R_UsedCachedStaticModelSurface((GfxStaticModelSurfaceCached *)&s_cache.trees[2]);
    assert(!s_cache.trees[2].usedlist.next && !s_cache.trees[2].frameCount);
    assert(s_cache.usedlist.next == (intptr_t)&s_cache.trees[0].usedlist);

    R_UsedCachedStaticModelSurface((GfxStaticModelSurfaceCached *)&s_cache.trees[1]);
    assert(s_cache.trees[1].frameCount == 9);
    assert(s_cache.usedlist.next == (intptr_t)&s_cache.trees[1].usedlist);
    assert(s_cache.usedlist.prev == (intptr_t)&s_cache.trees[0].usedlist);

    printf("CoD2x static model cache: pass\n");
    return 0;
}
