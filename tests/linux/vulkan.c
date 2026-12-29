/* A loader with up to two adapters. Never need a display or an installed driver. */
#include <assert.h>
#include <string.h>
#include "platform/linux_vulkan.c"

struct VkPhysicalDevice_T {
    VkPhysicalDeviceType type;
    uint32_t version;
    VkBool32 indexing;
    unsigned queries;
};
static struct VkPhysicalDevice_T intel = {VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU, VK_API_VERSION_1_3, 0, 0};
static struct VkPhysicalDevice_T amd = {VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU, VK_API_VERSION_1_3, 1, 0};
static struct VkPhysicalDevice_T cpu = {VK_PHYSICAL_DEVICE_TYPE_CPU, VK_API_VERSION_1_3, 1, 0};
static struct VkPhysicalDevice_T old = {VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU, VK_API_VERSION_1_2, 1, 0};
static VkPhysicalDevice adapters[2];

static VkResult Enumerate(VkInstance instance, uint32_t *count, VkPhysicalDevice *out)
{
    (void)instance;
    if (out)
        memcpy(out, adapters, *count * sizeof(*out));
    else
        *count = (adapters[0] != NULL) + (adapters[1] != NULL);
    return VK_SUCCESS;
}

static void Properties(VkPhysicalDevice device, VkPhysicalDeviceProperties *out)
{
    out->deviceType = device->type;
    out->apiVersion = device->version;
}

static void Features(VkPhysicalDevice device, VkPhysicalDeviceFeatures2 *out)
{
    ++device->queries;
    assert(out->sType == VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2);
    VkPhysicalDeviceVulkan12Features *v12 = out->pNext;
    assert(v12 && v12->sType == VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES);
    v12->descriptorIndexing = device->indexing;
    v12->descriptorBindingSampledImageUpdateAfterBind = 1;
    v12->descriptorBindingUpdateUnusedWhilePending = 1;
    v12->descriptorBindingPartiallyBound = 1;
    v12->runtimeDescriptorArray = 1;
}

static PFN_vkVoidFunction Lookup(VkInstance instance, const char *name)
{
    (void)instance;
    if (!strcmp(name, "vkEnumeratePhysicalDevices")) return (PFN_vkVoidFunction)Enumerate;
    if (!strcmp(name, "vkGetPhysicalDeviceProperties")) return (PFN_vkVoidFunction)Properties;
    if (!strcmp(name, "vkGetPhysicalDeviceFeatures2")) return (PFN_vkVoidFunction)Features;
    return NULL;
}

static const char *Probe(VkPhysicalDevice first, VkPhysicalDevice second)
{
    adapters[0] = first;
    adapters[1] = second;
    intel.queries = amd.queries = cpu.queries = old.queries = 0;
    return CheckAdapters(Lookup, VK_NULL_HANDLE);
}

int main(void)
{
    assert(Probe(NULL, NULL) == missing);
    assert(Probe(&old, NULL) == outdated && !old.queries);
    assert(Probe(&intel, NULL) == unsupported && intel.queries == 1);
    assert(!Probe(&intel, &amd) && intel.queries == 1 && amd.queries == 1);
    assert(!Probe(&amd, &intel) && amd.queries == 1 && !intel.queries);
    assert(!Probe(&old, &amd) && !old.queries && amd.queries == 1);
    assert(Probe(&old, &intel) == unsupported);
    assert(Probe(&cpu, &intel) == unsupported);
    assert(Probe(&intel, &cpu) == unsupported);
    assert(!Probe(&cpu, NULL));
    puts("PASS: missing, old, missing descriptor indexing, mixed adapters and software Vulkan");
}
