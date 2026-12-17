/* Exercise the estimate passed to retail hardware recommendations. */
#include "web/host_system.c"
#include <assert.h>
#include <stdio.h>

int main(void)
{
    EM_ASM({
        Object.defineProperty(globalThis, "navigator", {value: {}, configurable: true});
    });
    assert(emscripten_get_heap_size() < 384u * 1024 * 1024);
    assert(Host_MemorySizeInMB() == 512);
    EM_ASM({ navigator.deviceMemory = 0.25; });
    assert(Host_MemorySizeInMB() == 256);
    EM_ASM({ navigator.deviceMemory = 8; });
    assert(Host_MemorySizeInMB() == 8192);
    EM_ASM({ navigator.deviceMemory = NaN; });
    assert(Host_MemorySizeInMB() == 512);
    assert(emscripten_resize_heap(544u * 1024 * 1024));
    assert(Host_MemorySizeInMB() == (emscripten_get_heap_size() >> 20));
    puts("PASS browser system memory");
    return 0;
}
