#ifndef DP_SATURN_VULKAN_PRESENT_H
#define DP_SATURN_VULKAN_PRESENT_H

#include <SDL.h>
#include <vulkan/vulkan.h>

typedef struct {
    SDL_Window *window;
    VkSurfaceKHR surface;
    VkSwapchainKHR swapchain;
    VkImage *images;
    VkSemaphore *ready;
    uint32_t count;
    VkExtent2D extent;
    VkSemaphore acquired;
    VkImage source;
    VkDeviceMemory memory;
    uint32_t index;
    int rebuild, source_valid, refresh, displayed, display_on;
} DpSaturnPresent;

int dp_saturn_present_window(DpSaturnPresent *p, const char *title);
int dp_saturn_present_init(DpSaturnPresent *p, VkPhysicalDevice physical, VkDevice device);
void dp_saturn_present_close(DpSaturnPresent *p, VkInstance instance, VkDevice device);
int dp_saturn_present_acquire(DpSaturnPresent *p, VkPhysicalDevice physical, VkDevice device, uint32_t family);
void dp_saturn_present_record(DpSaturnPresent *p, VkCommandBuffer cmd, VkBuffer frame,
                              VkDeviceSize offset, uint32_t w, uint32_t h, int display_on);
int dp_saturn_present_submit(DpSaturnPresent *p, VkQueue queue);

#endif
