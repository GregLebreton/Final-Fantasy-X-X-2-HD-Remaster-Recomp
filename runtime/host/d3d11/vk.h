/* vk.h - the Vulkan device under the D3D11 layer (see docs/d3d11.md). Vulkan is loaded
 * through SDL (no link to a loader): every function used is a pointer listed here. */
#ifndef FFX_VK_H
#define FFX_VK_H
#define VK_NO_PROTOTYPES
#include <vulkan/vulkan.h>

#define FFX_VK_INSTANCE_FUNCS(X) \
    X(vkDestroyInstance) X(vkEnumeratePhysicalDevices) X(vkGetPhysicalDeviceProperties) \
    X(vkGetPhysicalDeviceQueueFamilyProperties) X(vkGetPhysicalDeviceMemoryProperties) \
    X(vkGetPhysicalDeviceFormatProperties) X(vkGetPhysicalDeviceFeatures) X(vkCreateDevice) \
    X(vkGetDeviceProcAddr) X(vkEnumerateDeviceExtensionProperties) X(vkGetPhysicalDeviceSurfaceSupportKHR) \
    X(vkGetPhysicalDeviceSurfaceCapabilitiesKHR) X(vkGetPhysicalDeviceSurfaceFormatsKHR) \
    X(vkGetPhysicalDeviceSurfacePresentModesKHR) X(vkDestroySurfaceKHR) X(vkGetPhysicalDeviceFeatures2)

#define FFX_VK_DEVICE_FUNCS(X) \
    X(vkGetDeviceQueue) X(vkDeviceWaitIdle) X(vkCreateSwapchainKHR) X(vkDestroySwapchainKHR) \
    X(vkGetSwapchainImagesKHR) X(vkAcquireNextImageKHR) X(vkQueuePresentKHR) X(vkQueueSubmit) \
    X(vkQueueWaitIdle) X(vkCreateCommandPool) X(vkAllocateCommandBuffers) X(vkBeginCommandBuffer) \
    X(vkEndCommandBuffer) X(vkCreateFence) X(vkWaitForFences) X(vkResetFences) X(vkCreateSemaphore) \
    X(vkCreateImage) X(vkDestroyImage) X(vkGetImageMemoryRequirements) X(vkAllocateMemory) X(vkFreeMemory) \
    X(vkBindImageMemory) X(vkCreateImageView) X(vkDestroyImageView) X(vkCreateBufferView) X(vkDestroyBufferView) X(vkCreateBuffer) X(vkDestroyBuffer) \
    X(vkGetBufferMemoryRequirements) X(vkBindBufferMemory) X(vkMapMemory) X(vkUnmapMemory) \
    X(vkCmdPipelineBarrier) X(vkCmdClearColorImage) X(vkCmdClearDepthStencilImage) X(vkCmdBlitImage) \
    X(vkCmdCopyBufferToImage) X(vkCmdCopyImage) X(vkCmdCopyBuffer) X(vkCmdCopyImageToBuffer) \
    X(vkCreateShaderModule) X(vkDestroyShaderModule) X(vkCreateDescriptorSetLayout) X(vkCreatePipelineLayout) \
    X(vkCreateGraphicsPipelines) X(vkCreatePipelineCache) X(vkGetPipelineCacheData) X(vkCreateSampler) \
    X(vkCreateDescriptorPool) X(vkResetDescriptorPool) X(vkAllocateDescriptorSets) X(vkUpdateDescriptorSets) \
    X(vkCmdBindPipeline) X(vkCmdBindDescriptorSets) X(vkCmdBindVertexBuffers) X(vkCmdBindIndexBuffer) \
    X(vkCmdDraw) X(vkCmdDrawIndexed) X(vkCmdSetViewport) X(vkCmdSetScissor) X(vkCmdSetBlendConstants) \
    X(vkCmdSetStencilReference) X(vkCmdBeginRendering) X(vkCmdEndRendering) X(vkCmdResolveImage) X(vkCmdFillBuffer) \
    X(vkCreateQueryPool) X(vkCmdResetQueryPool) X(vkCmdWriteTimestamp) X(vkGetQueryPoolResults)

#define X(f) extern PFN_##f f;
FFX_VK_INSTANCE_FUNCS(X)
FFX_VK_DEVICE_FUNCS(X)
#undef X

typedef struct {
    VkInstance inst;
    VkPhysicalDevice phys;
    VkPhysicalDeviceProperties props;
    VkPhysicalDeviceMemoryProperties mem;
    VkDevice dev;
    VkQueue queue;
    uint32_t qfam;
    VkSurfaceKHR surf;
    VkSwapchainKHR sc;
    VkSurfaceFormatKHR scfmt;
    VkExtent2D ext;
    uint32_t nimg;
    VkImage img[8];
    VkCommandPool pool;
    int bc;                         /* the GPU samples BC1-BC7 (desktop yes, Adreno no) */
    VkPhysicalDeviceFeatures feat;  /* what was enabled */
    int ready;
} ffx_vk_t;
extern ffx_vk_t g_vk;

/* A piece of device memory: a range of a shared block (or a block of its own when large). */
typedef struct {
    VkDeviceMemory mem;
    VkDeviceSize off, size;
    int block;                       /* -1: a dedicated allocation */
    uint8_t *map;                    /* host-visible: mapped at off */
} ffx_mem;

int ffx_vk_init(void);                                  /* 0: the device and the window's swapchain are up */
VkCommandBuffer ffx_vk_cmd(void);                       /* this frame's command buffer, recording */
/* Show `src` (w x h, in GENERAL layout) in the window using FFX_DISPLAY_MODE; ends the frame. */
void ffx_vk_present(VkImage src, uint32_t w, uint32_t h);
void ffx_vk_flush(void);                                /* submit what is recorded and wait (reads back) */
uint32_t ffx_vk_memtype(uint32_t bits, VkMemoryPropertyFlags want);
/* An image in device memory, moved to GENERAL in this frame's commands. */
int ffx_vk_image(const VkImageCreateInfo *ci, VkImage *img, ffx_mem *mem);
/* A buffer in memory of `props` (mapped when host-visible: mem->map). */
int ffx_vk_buffer(VkDeviceSize size, VkBufferUsageFlags usage, VkMemoryPropertyFlags props, VkBuffer *buf, ffx_mem *mem);
/* Upload space for this frame's copies: `size` bytes in a host-visible buffer (*buf at *off). */
uint8_t *ffx_vk_staging(VkDeviceSize size, VkBuffer *buf, VkDeviceSize *off);
/* Free once the GPU is done with the frame that used it. */
void ffx_vk_defer_image(VkImage img, const ffx_mem *mem);
void ffx_vk_defer_view(VkImageView v);
void ffx_vk_defer_buffer(VkBuffer b, const ffx_mem *mem);
/* Everything written so far is visible to everything after (the simple start: images stay in GENERAL). */
void ffx_vk_barrier(VkCommandBuffer cmd);

/* Draws run inside dynamic rendering; every other command must not. ffx_vk_cmd() first calls
 * the hook (d3d11_draw.c ends its rendering); draws record through ffx_vk_cmd_draw(). */
extern void (*ffx_vk_end_pass_hook)(void);
VkCommandBuffer ffx_vk_cmd_draw(void);
uint64_t ffx_vk_frame_id(void);                         /* counts frames: a ring copy is good for its own frame only */
/* Space in this frame's draw ring (vertex, index and uniform data the GPU reads where it lies). */
uint8_t *ffx_vk_ring(VkDeviceSize size, VkDeviceSize align, VkBuffer *buf, VkDeviceSize *off);
/* A descriptor set from this frame's pools (reset when the frame comes round again). */
VkDescriptorSet ffx_vk_descset(VkDescriptorSetLayout layout);
#endif
