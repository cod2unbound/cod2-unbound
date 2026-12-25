/* Exercise the estimate passed to retail hardware recommendations. */
#include "web/host_system.c"
#include <assert.h>
#include <stdio.h>

int main(void)
{
    EM_ASM({
        Object.defineProperty(globalThis, "navigator", {value: {}, configurable: true});
    });
    const int initialMB = (int)(emscripten_get_heap_size() >> 20);
    assert(initialMB > 0 && initialMB < 384);
    assert(Host_MemorySizeInMB() == 512);
    assert(Host_IsPreviousHeapEstimate(initialMB));
    assert(!Host_IsPreviousHeapEstimate(0));
    assert(!Host_IsPreviousHeapEstimate(initialMB + 32));
    EM_ASM({ navigator.deviceMemory = 0.25; });
    assert(Host_MemorySizeInMB() == 256);
    assert(!Host_IsPreviousHeapEstimate(initialMB));
    EM_ASM({ navigator.deviceMemory = 8; });
    assert(Host_MemorySizeInMB() == 8192);
    EM_ASM({ navigator.deviceMemory = NaN; });
    assert(Host_MemorySizeInMB() == 512);
    assert(emscripten_resize_heap(544u * 1024 * 1024));
    assert(Host_MemorySizeInMB() == (emscripten_get_heap_size() >> 20));
    assert(!Host_IsPreviousHeapEstimate(initialMB));
    puts("PASS browser system memory");
    return 0;
}
