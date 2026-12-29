# Linux graphics on older PCs

**Keep DXVK Native 3.1.1 for the release. Test 2.6.2 separately on Broadwell.**
Changing to 2.7.1 would leave the Intel HD 5500 failure intact. No older
runtime has been verified on that chip. A Vulkan version alone cannot
predict whether a particular driver will work.

| Native runtime | What matters for this game |
| --- | --- |
| [3.1.1](https://github.com/doitsujin/dxvk/blob/v3.1.1/src/dxvk/dxvk_device_info.cpp#L753-L969) | The binary accepts a 1.3 API version with enough features. The [supported driver baseline](https://github.com/doitsujin/dxvk/wiki/Driver-support) is Vulkan 1.4, RADV 25.0, NVIDIA 575.51.02, NVK and ANV 25.1. Requirements include descriptor indexing, update after bind, runtime arrays, robustness2, depth clipping, maintenance5/6 and load/store op none. Older GCN can work. The Radeon R7 M260 with RADV 26.0.8 reached the menu, a map and a local match in Original 1.3. |
| [2.7](https://github.com/doitsujin/dxvk/blob/v2.7/src/dxvk/dxvk_device_info.cpp#L690-L708) and [2.7.1](https://github.com/doitsujin/dxvk/blob/v2.7.1/src/dxvk/dxvk_device_info.cpp#L690-L807) | Vulkan 1.3, the same five descriptor features checked by the client, maintenance5, pipeline library, robustness2 and swapchain, among others. This rules out the same Intel driver. 2.7.1 is already pinned for development. |
| [2.6.2](https://github.com/doitsujin/dxvk/blob/v2.6.2/src/dxvk/dxvk_adapter.cpp#L303-L395) | Last release before that descriptor gate. Still requires [Vulkan 1.3](https://github.com/doitsujin/dxvk/blob/v2.6.2/src/dxvk/dxvk_device_filter.cpp#L36-L42), swapchain, robustness2 with null descriptors and robust buffer access, timeline semaphores, dynamic rendering and synchronization2. [D3D9](https://github.com/doitsujin/dxvk/blob/v2.6.2/src/d3d9/d3d9_device.cpp#L4220-L4261) also needs geometry shaders, mirror clamp, shader demotion, BC textures and multiple viewports. Its [internal push constant limit](https://github.com/doitsujin/dxvk/blob/v2.6.2/src/dxvk/dxvk_limits.h#L17) is 128 bytes. The contemporary [support table](https://github.com/doitsujin/dxvk/wiki/Driver-support/d8faa75d1cc72b5a4483037598e55f1838ad17ff) asks for 256 bytes and indexing. Treat this as an experiment outside published support. |
| [2.0–2.5](https://github.com/doitsujin/dxvk/releases/tag/v2.0) and [Native 1.9.2a](https://github.com/misyltoad/dxvk-native/releases/tag/native-1.9.2a) | Earlier 2.x still needs Vulkan 1.3. 2.4.1 has no SDL3 window backend. The archived 1.9.2a asks for Vulkan 1.1 and uses SDL2. It would need separate window, scaling and ABI checks. The 1.10.3 Windows DLL is no native substitute. |

**Which chips to test.** Mesa 26.0.8 [HasVK](https://github.com/chaotic-cx/mesa-mirror/blob/mesa-26.0.8/src/intel/vulkan_hasvk/anv_device.c#L344-L468)
disables descriptor indexing. Broadwell can expose 1.3 with softpin and
has the two robustness2 features. Haswell normally [reports 1.2](https://github.com/chaotic-cx/mesa-mirror/blob/mesa-26.0.8/src/intel/vulkan_hasvk/anv_device.c#L915-L920)
and lacks the Gen8 integer features. Do not promise 2.x there. For older
AMD, try current RADV first, including GCN, Polaris and Vega. For NVIDIA,
check the driver branch and features first. Maxwell and Pascal are worth
checking with an appropriate proprietary driver. Kepler on the legacy
470 driver falls below the supported 2.x floor. These are test candidates,
not a hardware certification list.

**Integration.** We ship the upstream library unchanged. The C vtable fix,
shader translation, gamma and readback are on our side. The [2.6.2 source](https://github.com/doitsujin/dxvk/blob/v2.6.2/src/wsi/wsi_platform.cpp#L14-L16)
has an SDL3 backend. Verify the archive's actual backend, headers, exports
and library hash before changing the SDK script. A separate build would
need its own feature probe, library pin, package check and license notice.
Test both editions on a single adapter and a hybrid PC, including a forced
refusal, menu, gamma, map, loopback join and clean exit. Keep the current
probe and package pins until those checks pass.
