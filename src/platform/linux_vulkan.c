/* Check the loader before DXVK starts. Its native D3D9 entry point can
 * terminate the process if all adapters are below the required version.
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

static const char *CheckAdapters(PFN_vkGetInstanceProcAddr lookup, VkInstance instance)
{
    PFN_vkEnumeratePhysicalDevices enumerate =
        (PFN_vkEnumeratePhysicalDevices)lookup(instance, "vkEnumeratePhysicalDevices");
    PFN_vkGetPhysicalDeviceProperties properties =
        (PFN_vkGetPhysicalDeviceProperties)lookup(instance, "vkGetPhysicalDeviceProperties");
    uint32_t count = 0;
    if (!enumerate || !properties || enumerate(instance, &count, NULL) != VK_SUCCESS || !count)
        return missing;

    VkPhysicalDevice *devices = calloc(count, sizeof(*devices));
    if (!devices)
        return "Not enough memory to check Vulkan graphics support.";
    const char *error = missing;
    VkResult result = enumerate(instance, &count, devices);
    if (result == VK_SUCCESS || result == VK_INCOMPLETE) {
        for (uint32_t i = 0; i < count; ++i) {
            VkPhysicalDeviceProperties info;
            properties(devices[i], &info);
            if (info.apiVersion >= VK_API_VERSION_1_3) {
                error = NULL;
                break;
            }
            error = outdated;
        }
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
