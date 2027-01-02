// A test-only Vulkan layer for the live window (tests/test_live_gpu.c): it counts the objects the renderer creates
// and what presenting returns, and can fail the swapchain or the device on demand.  One instance, one device at a
// time.  Enabled with VK_ADD_LAYER_PATH and VK_INSTANCE_LAYERS=VK_LAYER_DEEPEEL_probe.
#include <string.h>
#include <time.h>
#include <vulkan/vk_layer.h>
#include <vulkan/vulkan.h>
#include "probe.h"

static PFN_vkGetInstanceProcAddr next_gipa;
static PFN_vkGetDeviceProcAddr next_gdpa;
static uint64_t counts[DP_PROBE_COUNTS];
static int stale, lost;

#define API __attribute__((visibility("default")))
API uint64_t dp_probe_count(int which) { return __atomic_load_n(&counts[which], __ATOMIC_SEQ_CST); }
API void dp_probe_stale(int acquires) { __atomic_store_n(&stale, acquires, __ATOMIC_SEQ_CST); }
API void dp_probe_lose_device(void) { __atomic_store_n(&lost, 1, __ATOMIC_SEQ_CST); }
static void count(int which) { __atomic_add_fetch(&counts[which], 1, __ATOMIC_SEQ_CST); }

static VKAPI_ATTR VkResult VKAPI_CALL probe_CreateInstance(const VkInstanceCreateInfo *info, const VkAllocationCallbacks *a, VkInstance *out) {
    VkLayerInstanceCreateInfo *chain = (VkLayerInstanceCreateInfo *)info->pNext;
    while (chain && !(chain->sType == VK_STRUCTURE_TYPE_LOADER_INSTANCE_CREATE_INFO && chain->function == VK_LAYER_LINK_INFO))
        chain = (VkLayerInstanceCreateInfo *)chain->pNext;
    if (!chain) return VK_ERROR_INITIALIZATION_FAILED;
    next_gipa = chain->u.pLayerInfo->pfnNextGetInstanceProcAddr;
    chain->u.pLayerInfo = chain->u.pLayerInfo->pNext;
    return ((PFN_vkCreateInstance)next_gipa(NULL, "vkCreateInstance"))(info, a, out);
}
static VKAPI_ATTR VkResult VKAPI_CALL probe_CreateDevice(VkPhysicalDevice gpu, const VkDeviceCreateInfo *info, const VkAllocationCallbacks *a, VkDevice *out) {
    VkLayerDeviceCreateInfo *chain = (VkLayerDeviceCreateInfo *)info->pNext;
    while (chain && !(chain->sType == VK_STRUCTURE_TYPE_LOADER_DEVICE_CREATE_INFO && chain->function == VK_LAYER_LINK_INFO))
        chain = (VkLayerDeviceCreateInfo *)chain->pNext;
    if (!chain) return VK_ERROR_INITIALIZATION_FAILED;
    const PFN_vkGetInstanceProcAddr gipa = chain->u.pLayerInfo->pfnNextGetInstanceProcAddr;
    next_gdpa = chain->u.pLayerInfo->pfnNextGetDeviceProcAddr;
    chain->u.pLayerInfo = chain->u.pLayerInfo->pNext;
    const VkResult r = ((PFN_vkCreateDevice)gipa(NULL, "vkCreateDevice"))(gpu, info, a, out);
    if (r == VK_SUCCESS) { count(DP_PROBE_DEVICE); __atomic_store_n(&lost, 0, __ATOMIC_SEQ_CST); }
    return r;
}
#define NEXT(dev, name) ((PFN_##name)next_gdpa(dev, #name))
// An object creation that is only counted.
#define COUNTED(name, which, params, args) \
    static VKAPI_ATTR VkResult VKAPI_CALL probe_##name params { count(which); return NEXT(device, vk##name) args; }
static uint64_t now_ns(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (uint64_t)t.tv_sec * 1000000000u + t.tv_nsec; }
// Counted and timed: what an upload costs when the renderer allocates for it.
#define TIMED(name, which, params, args) \
    static VKAPI_ATTR VkResult VKAPI_CALL probe_##name params { count(which); const uint64_t t0 = now_ns(); \
        const VkResult r = NEXT(device, vk##name) args; __atomic_add_fetch(&counts[DP_PROBE_ALLOC_NS], now_ns() - t0, __ATOMIC_SEQ_CST); return r; }
TIMED(AllocateMemory, DP_PROBE_MEMORY, (VkDevice device, const VkMemoryAllocateInfo *i, const VkAllocationCallbacks *a, VkDeviceMemory *o), (device, i, a, o))
TIMED(CreateBuffer, DP_PROBE_BUFFER, (VkDevice device, const VkBufferCreateInfo *i, const VkAllocationCallbacks *a, VkBuffer *o), (device, i, a, o))
COUNTED(CreateImage, DP_PROBE_IMAGE, (VkDevice device, const VkImageCreateInfo *i, const VkAllocationCallbacks *a, VkImage *o), (device, i, a, o))
COUNTED(CreateImageView, DP_PROBE_VIEW, (VkDevice device, const VkImageViewCreateInfo *i, const VkAllocationCallbacks *a, VkImageView *o), (device, i, a, o))
COUNTED(CreateFramebuffer, DP_PROBE_OTHER, (VkDevice device, const VkFramebufferCreateInfo *i, const VkAllocationCallbacks *a, VkFramebuffer *o), (device, i, a, o))
COUNTED(CreateDescriptorPool, DP_PROBE_OTHER, (VkDevice device, const VkDescriptorPoolCreateInfo *i, const VkAllocationCallbacks *a, VkDescriptorPool *o), (device, i, a, o))
COUNTED(CreateCommandPool, DP_PROBE_OTHER, (VkDevice device, const VkCommandPoolCreateInfo *i, const VkAllocationCallbacks *a, VkCommandPool *o), (device, i, a, o))
COUNTED(AllocateCommandBuffers, DP_PROBE_OTHER, (VkDevice device, const VkCommandBufferAllocateInfo *i, VkCommandBuffer *o), (device, i, o))
COUNTED(CreateFence, DP_PROBE_OTHER, (VkDevice device, const VkFenceCreateInfo *i, const VkAllocationCallbacks *a, VkFence *o), (device, i, a, o))
COUNTED(CreateSemaphore, DP_PROBE_OTHER, (VkDevice device, const VkSemaphoreCreateInfo *i, const VkAllocationCallbacks *a, VkSemaphore *o), (device, i, a, o))
COUNTED(CreateSampler, DP_PROBE_OTHER, (VkDevice device, const VkSamplerCreateInfo *i, const VkAllocationCallbacks *a, VkSampler *o), (device, i, a, o))
COUNTED(CreateSwapchainKHR, DP_PROBE_SWAPCHAIN, (VkDevice device, const VkSwapchainCreateInfoKHR *i, const VkAllocationCallbacks *a, VkSwapchainKHR *o), (device, i, a, o))

// The queue and command functions take no device: one device at a time, remembered when they are asked for.
static VkDevice current;
static VKAPI_ATTR VkResult VKAPI_CALL probe_QueueSubmit(VkQueue queue, uint32_t n, const VkSubmitInfo *s, VkFence fence) {
    if (__atomic_load_n(&lost, __ATOMIC_SEQ_CST)) { count(DP_PROBE_LOST); return VK_ERROR_DEVICE_LOST; }
    return NEXT(current, vkQueueSubmit)(queue, n, s, fence);
}
static VKAPI_ATTR VkResult VKAPI_CALL probe_QueuePresentKHR(VkQueue queue, const VkPresentInfoKHR *info) {
    if (__atomic_load_n(&lost, __ATOMIC_SEQ_CST)) { count(DP_PROBE_LOST); return VK_ERROR_DEVICE_LOST; }
    const VkResult r = NEXT(current, vkQueuePresentKHR)(queue, info);
    count(DP_PROBE_PRESENT);
    if (r == VK_ERROR_OUT_OF_DATE_KHR || r == VK_SUBOPTIMAL_KHR) count(DP_PROBE_STALE);
    return r;
}
static VKAPI_ATTR VkResult VKAPI_CALL probe_AcquireNextImageKHR(VkDevice device, VkSwapchainKHR chain, uint64_t timeout, VkSemaphore sem, VkFence fence, uint32_t *index) {
    if (__atomic_load_n(&lost, __ATOMIC_SEQ_CST)) { count(DP_PROBE_LOST); return VK_ERROR_DEVICE_LOST; }
    if (__atomic_load_n(&stale, __ATOMIC_SEQ_CST) > 0) { __atomic_sub_fetch(&stale, 1, __ATOMIC_SEQ_CST); count(DP_PROBE_STALE); return VK_ERROR_OUT_OF_DATE_KHR; }
    const VkResult r = NEXT(device, vkAcquireNextImageKHR)(device, chain, timeout, sem, fence, index);
    if (r == VK_ERROR_OUT_OF_DATE_KHR || r == VK_SUBOPTIMAL_KHR) count(DP_PROBE_STALE);
    return r;
}

#define HOOK(name) if (!strcmp(fn, "vk" #name)) return (PFN_vkVoidFunction)probe_##name
static PFN_vkVoidFunction device_hook(const char *fn) {
    HOOK(AllocateMemory); HOOK(CreateBuffer); HOOK(CreateImage); HOOK(CreateImageView); HOOK(CreateFramebuffer);
    HOOK(CreateDescriptorPool); HOOK(CreateCommandPool); HOOK(AllocateCommandBuffers); HOOK(CreateFence);
    HOOK(CreateSemaphore); HOOK(CreateSampler); HOOK(CreateSwapchainKHR); HOOK(QueueSubmit); HOOK(QueuePresentKHR);
    HOOK(AcquireNextImageKHR);
    return NULL;
}
static VKAPI_ATTR PFN_vkVoidFunction VKAPI_CALL probe_GetDeviceProcAddr(VkDevice device, const char *fn) {
    if (!strcmp(fn, "vkGetDeviceProcAddr")) return (PFN_vkVoidFunction)probe_GetDeviceProcAddr;
    const PFN_vkVoidFunction real = next_gdpa(device, fn);
    current = device;
    const PFN_vkVoidFunction hook = device_hook(fn);
    return real && hook ? hook : real;
}
static VKAPI_ATTR PFN_vkVoidFunction VKAPI_CALL probe_GetInstanceProcAddr(VkInstance instance, const char *fn) {
    if (!strcmp(fn, "vkGetInstanceProcAddr")) return (PFN_vkVoidFunction)probe_GetInstanceProcAddr;
    if (!strcmp(fn, "vkGetDeviceProcAddr")) return (PFN_vkVoidFunction)probe_GetDeviceProcAddr;
    HOOK(CreateInstance);
    HOOK(CreateDevice);
    return next_gipa ? next_gipa(instance, fn) : NULL;
}
API VKAPI_ATTR VkResult VKAPI_CALL vkNegotiateLoaderLayerInterfaceVersion(VkNegotiateLayerInterface *v) {
    if (v->loaderLayerInterfaceVersion > 2) v->loaderLayerInterfaceVersion = 2;
    v->pfnGetInstanceProcAddr = probe_GetInstanceProcAddr;
    v->pfnGetDeviceProcAddr = probe_GetDeviceProcAddr;
    v->pfnGetPhysicalDeviceProcAddr = NULL;
    return VK_SUCCESS;
}
