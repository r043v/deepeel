#ifndef DP_SATURN_VULKAN_VIDEO_H
#define DP_SATURN_VULKAN_VIDEO_H

#include "saturn_vdp.h"

typedef struct DpSaturnVulkan DpSaturnVulkan;

#define DP_SATURN_DSY_IMAGE_BYTES (320u * 224u * 3u)

DpSaturnVulkan *dp_saturn_vulkan_create(void);
DpSaturnVulkan *dp_saturn_vulkan_create_window(const char *title);
int dp_saturn_vulkan_window_closed(DpSaturnVulkan *video);
void dp_saturn_vulkan_window_title(DpSaturnVulkan *video, const char *title);
void dp_saturn_vulkan_close(DpSaturnVulkan *video);

// Pass a sprite buffer to read back the raw 512 x 256 VDP1 framebuffer.
int dp_saturn_vulkan_draw_vdp1(DpSaturnVulkan *v, const uint8_t *vram, unsigned buffer);
int dp_saturn_vulkan_access_vdp1(DpSaturnVulkan *v, unsigned buffer,
                               uint8_t *framebuffer, SaturnVdp1Access access);
int dp_saturn_vulkan_render(DpSaturnVulkan *video, const Saturn *saturn,
                           uint16_t *sprites, uint32_t *argb,
                           unsigned *width, unsigned *height);

int dp_saturn_vulkan_capture(DpSaturnVulkan *video, const Saturn *saturn,
                            uint8_t rgb[DP_SATURN_DSY_IMAGE_BYTES]);

#endif
