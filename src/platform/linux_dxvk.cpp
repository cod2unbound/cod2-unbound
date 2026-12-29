// Native DXVK can throw across its C entry point when no adapter survives
// its filters. Let the normal graphics error path handle that, including
// failures after the Vulkan probe (e.g. a user-supplied device filter).
#include <cstdint>
#include <d3d9.h>

extern "C" IDirect3D9 *LinuxDXVK_Create() noexcept
{
    try {
        return Direct3DCreate9(D3D_SDK_VERSION);
    } catch (...) {
        return nullptr;
    }
}
