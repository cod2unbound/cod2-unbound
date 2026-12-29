/* Check the loader before DXVK starts. Its native D3D9 entry point can
 * terminate the process if no adapter supports the required features.
 * The loader is optional at link time so we can also explain its absence. */
#define VK_NO_PROTOTYPES
#include <vulkan/vulkan_core.h>
#include <SDL2/SDL.h>
#include <stdlib.h>

static const char missing[] =
    "No compatible Vulkan graphics driver was found. Install the 64-bit Vulkan loader "
    "and the driver for your GPU, then restart the game.";
static const char outdated[] =
    "Your graphics driver is too old for this game. Vulkan 1.3 or later is required. "
    "Update the 64-bit Vulkan driver for your GPU, then restart the game.";

static const char unsupported[] =
    "This graphics chip or driver lacks Vulkan features the game needs. "
    "Update your 64-bit graphics driver or use a different graphics chip.";

/* Both native SDK versions require this group of descriptor features.
 * A driver can advertise Vulkan 1.3 without them. DXVK makes the final
 * choice among matching adapters and checks its version-specific extensions. */
static int SupportsDescriptors(PFN_vkGetPhysicalDeviceFeatures2 query, VkPhysicalDevice device)
{
    VkPhysicalDeviceVulkan12Features v12 = {
        .sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES
    };
    VkPhysicalDeviceFeatures2 features = {
        .sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2, .pNext = &v12
    };
    query(device, &features);
    return v12.descriptorIndexing && v12.descriptorBindingSampledImageUpdateAfterBind &&
           v12.descriptorBindingUpdateUnusedWhilePending && v12.descriptorBindingPartiallyBound &&
           v12.runtimeDescriptorArray;
}

static const char *CheckAdapters(PFN_vkGetInstanceProcAddr lookup, VkInstance instance)
{
    PFN_vkEnumeratePhysicalDevices enumerate =
        (PFN_vkEnumeratePhysicalDevices)lookup(instance, "vkEnumeratePhysicalDevices");
    PFN_vkGetPhysicalDeviceProperties properties =
        (PFN_vkGetPhysicalDeviceProperties)lookup(instance, "vkGetPhysicalDeviceProperties");
    PFN_vkGetPhysicalDeviceFeatures2 features =
        (PFN_vkGetPhysicalDeviceFeatures2)lookup(instance, "vkGetPhysicalDeviceFeatures2");
    uint32_t count = 0;
    if (!enumerate || !properties || !features ||
        enumerate(instance, &count, NULL) != VK_SUCCESS || !count)
        return missing;

    VkPhysicalDevice *devices = calloc(count, sizeof(*devices));
    if (!devices)
        return "Not enough memory to check Vulkan graphics support.";
    const char *error = missing;
    VkResult result = enumerate(instance, &count, devices);
    if (result == VK_SUCCESS || result == VK_INCOMPLETE) {
        /* DXVK ignores software devices whenever it sees hardware,
         * even when none of the hardware meets the requirements. */
        const char *software = missing;
        for (uint32_t i = 0; i < count; ++i) {
            VkPhysicalDeviceProperties info;
            properties(devices[i], &info);
            const char **reason = info.deviceType == VK_PHYSICAL_DEVICE_TYPE_CPU ? &software : &error;
            if (info.apiVersion < VK_API_VERSION_1_3) {
                if (*reason == missing)
                    *reason = outdated;
            } else if (SupportsDescriptors(features, devices[i])) {
                *reason = NULL;
                if (reason == &error)
                    break;
            } else if (*reason) {
                *reason = unsupported;
            }
        }
        if (error == missing)
            error = software;
    }
    free(devices);
    return error;
}

static const char *CheckLoader(PFN_vkGetInstanceProcAddr lookup)
{
    if (!lookup)
        return missing;
    PFN_vkEnumerateInstanceVersion version =
        (PFN_vkEnumerateInstanceVersion)lookup(NULL, "vkEnumerateInstanceVersion");
    uint32_t api;
    if (!version || version(&api) != VK_SUCCESS || api < VK_API_VERSION_1_3)
        return outdated;
    PFN_vkCreateInstance create = (PFN_vkCreateInstance)lookup(NULL, "vkCreateInstance");
    const VkApplicationInfo app = {
        .sType = VK_STRUCTURE_TYPE_APPLICATION_INFO, .apiVersion = VK_API_VERSION_1_3
    };
    const VkInstanceCreateInfo options = {
        .sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO, .pApplicationInfo = &app
    };
    VkInstance instance;
    if (!create || create(&options, NULL, &instance) != VK_SUCCESS)
        return missing;
    const char *error = CheckAdapters(lookup, instance);
    PFN_vkDestroyInstance destroy = (PFN_vkDestroyInstance)lookup(instance, "vkDestroyInstance");
    destroy(instance, NULL);
    return error;
}

const char *LinuxVulkan_CheckDriver(void)
{
    static int checked;
    if (checked)
        return NULL;
    void *library = SDL_LoadObject("libvulkan.so.1");
    if (!library)
        return missing;
    const char *error = CheckLoader((PFN_vkGetInstanceProcAddr)SDL_LoadFunction(library, "vkGetInstanceProcAddr"));
    SDL_UnloadObject(library);
    checked = !error;
    return error;
}
