// engine/rendering/gpu_vk.cpp — Vulkan 1.1 backend.
//
// Self-contained: vulkan.h comes from vendored Vulkan-Headers and the
// loader (vulkan-1.dll / libvulkan.so.1) is resolved at runtime, so the
// build needs no Vulkan SDK.  Shaders are precompiled SPIR-V embedded via
// engine/rendering/shaders/*.spv.h (regenerate with tools/compile_shaders.sh).
// Design: 2 frames in flight, host-visible streaming vertex buffers,
// dynamic viewport/scissor, push-constant transform, one font descriptor.
#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#define VK_USE_PLATFORM_WIN32_KHR 1
#else
#include <dlfcn.h>
#include <X11/Xlib.h>
#define VK_USE_PLATFORM_XLIB_KHR 1
#endif

#include "third_party/vulkan/include/vulkan/vulkan.h"

#include <cstddef>
#include <cstdint>
#include <algorithm>
#include <cstring>
#include <memory>
#include <vector>

#include "engine/core/log.h"
#include "engine/rendering/gpu_backend.h"
#include "engine/rendering/shaders/prism_frag.spv.h"
#include "engine/rendering/shaders/prism_vert.spv.h"

namespace prism::gpu {
namespace {

constexpr int kFramesInFlight = 2;

bool load_vulkan();

// Loaded Vulkan entry points (global + instance level we need).
PFN_vkGetInstanceProcAddr vkGetInstanceProcAddr_ = nullptr;
PFN_vkCreateInstance vkCreateInstance_ = nullptr;
PFN_vkDestroyInstance vkDestroyInstance_ = nullptr;
PFN_vkEnumeratePhysicalDevices vkEnumeratePhysicalDevices_ = nullptr;
PFN_vkGetPhysicalDeviceMemoryProperties vkGetPhysicalDeviceMemoryProperties_ = nullptr;
PFN_vkGetPhysicalDeviceQueueFamilyProperties vkGetPhysicalDeviceQueueFamilyProperties_ =
    nullptr;
PFN_vkGetPhysicalDeviceSurfaceSupportKHR vkGetPhysicalDeviceSurfaceSupportKHR_ = nullptr;
PFN_vkGetPhysicalDeviceSurfaceCapabilitiesKHR vkGetPhysicalDeviceSurfaceCapabilitiesKHR_ =
    nullptr;
PFN_vkGetPhysicalDeviceSurfaceFormatsKHR vkGetPhysicalDeviceSurfaceFormatsKHR_ = nullptr;
PFN_vkGetPhysicalDeviceSurfacePresentModesKHR vkGetPhysicalDeviceSurfacePresentModesKHR_ =
    nullptr;
PFN_vkCreateDevice vkCreateDevice_ = nullptr;
PFN_vkDestroyDevice vkDestroyDevice_ = nullptr;
PFN_vkGetDeviceQueue vkGetDeviceQueue_ = nullptr;
PFN_vkCreateSwapchainKHR vkCreateSwapchainKHR_ = nullptr;
PFN_vkDestroySwapchainKHR vkDestroySwapchainKHR_ = nullptr;
PFN_vkGetSwapchainImagesKHR vkGetSwapchainImagesKHR_ = nullptr;
PFN_vkAcquireNextImageKHR vkAcquireNextImageKHR_ = nullptr;
PFN_vkQueuePresentKHR vkQueuePresentKHR_ = nullptr;
PFN_vkCreateRenderPass vkCreateRenderPass_ = nullptr;
PFN_vkDestroyRenderPass vkDestroyRenderPass_ = nullptr;
PFN_vkCreateFramebuffer vkCreateFramebuffer_ = nullptr;
PFN_vkDestroyFramebuffer vkDestroyFramebuffer_ = nullptr;
PFN_vkCreateShaderModule vkCreateShaderModule_ = nullptr;
PFN_vkDestroyShaderModule vkDestroyShaderModule_ = nullptr;
PFN_vkCreatePipelineLayout vkCreatePipelineLayout_ = nullptr;
PFN_vkDestroyPipelineLayout vkDestroyPipelineLayout_ = nullptr;
PFN_vkCreateGraphicsPipelines vkCreateGraphicsPipelines_ = nullptr;
PFN_vkDestroyPipeline vkDestroyPipeline_ = nullptr;
PFN_vkCreateDescriptorSetLayout vkCreateDescriptorSetLayout_ = nullptr;
PFN_vkDestroyDescriptorSetLayout vkDestroyDescriptorSetLayout_ = nullptr;
PFN_vkCreateDescriptorPool vkCreateDescriptorPool_ = nullptr;
PFN_vkDestroyDescriptorPool vkDestroyDescriptorPool_ = nullptr;
PFN_vkAllocateDescriptorSets vkAllocateDescriptorSets_ = nullptr;
PFN_vkUpdateDescriptorSets vkUpdateDescriptorSets_ = nullptr;
PFN_vkCreateCommandPool vkCreateCommandPool_ = nullptr;
PFN_vkDestroyCommandPool vkDestroyCommandPool_ = nullptr;
PFN_vkAllocateCommandBuffers vkAllocateCommandBuffers_ = nullptr;
PFN_vkFreeCommandBuffers vkFreeCommandBuffers_ = nullptr;
PFN_vkBeginCommandBuffer vkBeginCommandBuffer_ = nullptr;
PFN_vkEndCommandBuffer vkEndCommandBuffer_ = nullptr;
PFN_vkResetCommandBuffer vkResetCommandBuffer_ = nullptr;
PFN_vkCreateSemaphore vkCreateSemaphore_ = nullptr;
PFN_vkDestroySemaphore vkDestroySemaphore_ = nullptr;
PFN_vkCreateFence vkCreateFence_ = nullptr;
PFN_vkDestroyFence vkDestroyFence_ = nullptr;
PFN_vkWaitForFences vkWaitForFences_ = nullptr;
PFN_vkResetFences vkResetFences_ = nullptr;
PFN_vkQueueSubmit vkQueueSubmit_ = nullptr;
PFN_vkQueueWaitIdle vkQueueWaitIdle_ = nullptr;
PFN_vkDeviceWaitIdle vkDeviceWaitIdle_ = nullptr;
PFN_vkCreateBuffer vkCreateBuffer_ = nullptr;
PFN_vkDestroyBuffer vkDestroyBuffer_ = nullptr;
PFN_vkGetBufferMemoryRequirements vkGetBufferMemoryRequirements_ = nullptr;
PFN_vkAllocateMemory vkAllocateMemory_ = nullptr;
PFN_vkFreeMemory vkFreeMemory_ = nullptr;
PFN_vkBindBufferMemory vkBindBufferMemory_ = nullptr;
PFN_vkMapMemory vkMapMemory_ = nullptr;
PFN_vkUnmapMemory vkUnmapMemory_ = nullptr;
PFN_vkCreateImage vkCreateImage_ = nullptr;
PFN_vkDestroyImage vkDestroyImage_ = nullptr;
PFN_vkGetImageMemoryRequirements vkGetImageMemoryRequirements_ = nullptr;
PFN_vkBindImageMemory vkBindImageMemory_ = nullptr;
PFN_vkCreateImageView vkCreateImageView_ = nullptr;
PFN_vkDestroyImageView vkDestroyImageView_ = nullptr;
PFN_vkCreateSampler vkCreateSampler_ = nullptr;
PFN_vkDestroySampler vkDestroySampler_ = nullptr;
PFN_vkCmdBeginRenderPass vkCmdBeginRenderPass_ = nullptr;
PFN_vkCmdEndRenderPass vkCmdEndRenderPass_ = nullptr;
PFN_vkCmdBindPipeline vkCmdBindPipeline_ = nullptr;
PFN_vkCmdSetViewport vkCmdSetViewport_ = nullptr;
PFN_vkCmdSetScissor vkCmdSetScissor_ = nullptr;
PFN_vkCmdBindVertexBuffers vkCmdBindVertexBuffers_ = nullptr;
PFN_vkCmdBindIndexBuffer vkCmdBindIndexBuffer_ = nullptr;
PFN_vkCmdBindDescriptorSets vkCmdBindDescriptorSets_ = nullptr;
PFN_vkCmdDrawIndexed vkCmdDrawIndexed_ = nullptr;
PFN_vkCmdCopyBufferToImage vkCmdCopyBufferToImage_ = nullptr;
PFN_vkCmdPipelineBarrier vkCmdPipelineBarrier_ = nullptr;
PFN_vkCmdPushConstants vkCmdPushConstants_ = nullptr;
#if defined(_WIN32)
PFN_vkCreateWin32SurfaceKHR vkCreateWin32SurfaceKHR_ = nullptr;
#else
PFN_vkCreateXlibSurfaceKHR vkCreateXlibSurfaceKHR_ = nullptr;
#endif
PFN_vkDestroySurfaceKHR vkDestroySurfaceKHR_ = nullptr;

bool load_vulkan() {
#if defined(_WIN32)
    static HMODULE lib = LoadLibraryA("vulkan-1.dll");
#else
    static void* lib = dlopen("libvulkan.so.1", RTLD_LAZY | RTLD_LOCAL);
    if (!lib) {
        lib = dlopen("libvulkan.so", RTLD_LAZY | RTLD_LOCAL);
    }
#endif
    if (!lib) {
        return false;
    }
#if defined(_WIN32)
    vkGetInstanceProcAddr_ = reinterpret_cast<PFN_vkGetInstanceProcAddr>(
        GetProcAddress(lib, "vkGetInstanceProcAddr"));
#else
    vkGetInstanceProcAddr_ = reinterpret_cast<PFN_vkGetInstanceProcAddr>(
        dlsym(lib, "vkGetInstanceProcAddr"));
#endif
    if (!vkGetInstanceProcAddr_) {
        return false;
    }
    auto g = [](const char* name) -> void* {
        return reinterpret_cast<void*>(vkGetInstanceProcAddr_(nullptr, name));
    };
    vkCreateInstance_ = reinterpret_cast<PFN_vkCreateInstance>(g("vkCreateInstance"));
    vkEnumeratePhysicalDevices_ =
        reinterpret_cast<PFN_vkEnumeratePhysicalDevices>(g("vkEnumeratePhysicalDevices"));
    vkGetPhysicalDeviceMemoryProperties_ =
        reinterpret_cast<PFN_vkGetPhysicalDeviceMemoryProperties>(
            g("vkGetPhysicalDeviceMemoryProperties"));
    return vkCreateInstance_ && vkEnumeratePhysicalDevices_;
}

#define VK_LOAD_I(name) \
    name##_ = reinterpret_cast<PFN_##name>(vkGetInstanceProcAddr_(instance, #name))

bool load_instance_level(VkInstance instance) {
    VK_LOAD_I(vkDestroyInstance);
    VK_LOAD_I(vkGetPhysicalDeviceQueueFamilyProperties);
    VK_LOAD_I(vkGetPhysicalDeviceSurfaceSupportKHR);
    VK_LOAD_I(vkGetPhysicalDeviceSurfaceCapabilitiesKHR);
    VK_LOAD_I(vkGetPhysicalDeviceSurfaceFormatsKHR);
    VK_LOAD_I(vkGetPhysicalDeviceSurfacePresentModesKHR);
    VK_LOAD_I(vkCreateDevice);
    VK_LOAD_I(vkDestroyDevice);
    VK_LOAD_I(vkGetDeviceQueue);
    VK_LOAD_I(vkCreateSwapchainKHR);
    VK_LOAD_I(vkDestroySwapchainKHR);
    VK_LOAD_I(vkGetSwapchainImagesKHR);
    VK_LOAD_I(vkAcquireNextImageKHR);
    VK_LOAD_I(vkQueuePresentKHR);
    VK_LOAD_I(vkCreateRenderPass);
    VK_LOAD_I(vkDestroyRenderPass);
    VK_LOAD_I(vkCreateFramebuffer);
    VK_LOAD_I(vkDestroyFramebuffer);
    VK_LOAD_I(vkCreateShaderModule);
    VK_LOAD_I(vkDestroyShaderModule);
    VK_LOAD_I(vkCreatePipelineLayout);
    VK_LOAD_I(vkDestroyPipelineLayout);
    VK_LOAD_I(vkCreateGraphicsPipelines);
    VK_LOAD_I(vkDestroyPipeline);
    VK_LOAD_I(vkCreateDescriptorSetLayout);
    VK_LOAD_I(vkDestroyDescriptorSetLayout);
    VK_LOAD_I(vkCreateDescriptorPool);
    VK_LOAD_I(vkDestroyDescriptorPool);
    VK_LOAD_I(vkAllocateDescriptorSets);
    VK_LOAD_I(vkUpdateDescriptorSets);
    VK_LOAD_I(vkCreateCommandPool);
    VK_LOAD_I(vkDestroyCommandPool);
    VK_LOAD_I(vkAllocateCommandBuffers);
    VK_LOAD_I(vkFreeCommandBuffers);
    VK_LOAD_I(vkBeginCommandBuffer);
    VK_LOAD_I(vkEndCommandBuffer);
    VK_LOAD_I(vkResetCommandBuffer);
    VK_LOAD_I(vkCreateSemaphore);
    VK_LOAD_I(vkDestroySemaphore);
    VK_LOAD_I(vkCreateFence);
    VK_LOAD_I(vkDestroyFence);
    VK_LOAD_I(vkWaitForFences);
    VK_LOAD_I(vkResetFences);
    VK_LOAD_I(vkQueueSubmit);
    VK_LOAD_I(vkQueueWaitIdle);
    VK_LOAD_I(vkDeviceWaitIdle);
    VK_LOAD_I(vkCreateBuffer);
    VK_LOAD_I(vkDestroyBuffer);
    VK_LOAD_I(vkGetBufferMemoryRequirements);
    VK_LOAD_I(vkAllocateMemory);
    VK_LOAD_I(vkFreeMemory);
    VK_LOAD_I(vkBindBufferMemory);
    VK_LOAD_I(vkMapMemory);
    VK_LOAD_I(vkUnmapMemory);
    VK_LOAD_I(vkCreateImage);
    VK_LOAD_I(vkDestroyImage);
    VK_LOAD_I(vkGetImageMemoryRequirements);
    VK_LOAD_I(vkBindImageMemory);
    VK_LOAD_I(vkCreateImageView);
    VK_LOAD_I(vkDestroyImageView);
    VK_LOAD_I(vkCreateSampler);
    VK_LOAD_I(vkDestroySampler);
    VK_LOAD_I(vkCmdBeginRenderPass);
    VK_LOAD_I(vkCmdEndRenderPass);
    VK_LOAD_I(vkCmdBindPipeline);
    VK_LOAD_I(vkCmdSetViewport);
    VK_LOAD_I(vkCmdSetScissor);
    VK_LOAD_I(vkCmdBindVertexBuffers);
    VK_LOAD_I(vkCmdBindIndexBuffer);
    VK_LOAD_I(vkCmdBindDescriptorSets);
    VK_LOAD_I(vkCmdDrawIndexed);
    VK_LOAD_I(vkCmdCopyBufferToImage);
    VK_LOAD_I(vkCmdPipelineBarrier);
    VK_LOAD_I(vkCmdPushConstants);
#if defined(_WIN32)
    VK_LOAD_I(vkCreateWin32SurfaceKHR);
#else
    VK_LOAD_I(vkCreateXlibSurfaceKHR);
#endif
    VK_LOAD_I(vkDestroySurfaceKHR);
    return vkCreateDevice_ && vkCreateSwapchainKHR_ && vkCmdDrawIndexed_;
}
#undef VK_LOAD_I

struct Frame {
    VkCommandBuffer cmd = VK_NULL_HANDLE;
    VkSemaphore image_available = VK_NULL_HANDLE;
    VkSemaphore render_finished = VK_NULL_HANDLE;
    VkFence in_flight = VK_NULL_HANDLE;
    VkBuffer vbo = VK_NULL_HANDLE;
    VkDeviceMemory vbo_mem = VK_NULL_HANDLE;
    VkBuffer ibo = VK_NULL_HANDLE;
    VkDeviceMemory ibo_mem = VK_NULL_HANDLE;
    size_t vbo_size = 0, ibo_size = 0;
    void* vbo_map = nullptr;
    void* ibo_map = nullptr;
};

class VkDeviceImpl final : public Device {
public:
    ~VkDeviceImpl() override { shutdown(); }

    const char* name() const override { return "vulkan"; }

    bool resize(int width, int height) override {
        if (width > 0 && height > 0 && (width != width_ || height != height_)) {
            width_ = width;
            height_ = height;
            swapchain_dirty_ = true;
        }
        return true;
    }

    bool render(const r::DrawList& list, const AtlasTexture& atlas, float scale,
                Color clear) override;
    bool present() override;

    // --- state ---
    VkInstance instance = VK_NULL_HANDLE;
    VkSurfaceKHR surface = VK_NULL_HANDLE;
    VkPhysicalDevice gpu = VK_NULL_HANDLE;
    VkDevice device = VK_NULL_HANDLE;
    VkQueue queue = VK_NULL_HANDLE;
    uint32_t queue_family = 0;
    VkSwapchainKHR swapchain = VK_NULL_HANDLE;
    VkFormat format = VK_FORMAT_B8G8R8A8_UNORM;
    VkExtent2D extent{0, 0};
    std::vector<VkImage> images;
    std::vector<VkImageView> image_views;
    std::vector<VkFramebuffer> framebuffers;
    VkRenderPass render_pass = VK_NULL_HANDLE;
    VkPipelineLayout pipeline_layout = VK_NULL_HANDLE;
    VkPipeline pipeline = VK_NULL_HANDLE;
    VkDescriptorSetLayout dsl = VK_NULL_HANDLE;
    VkDescriptorPool dpool = VK_NULL_HANDLE;
    VkDescriptorSet dset = VK_NULL_HANDLE;       // font atlas
    VkDescriptorSet dset_white = VK_NULL_HANDLE; // 1x1 white (solid fills)
    VkCommandPool cmd_pool = VK_NULL_HANDLE;
    VkSampler sampler = VK_NULL_HANDLE;
    VkImage atlas_image = VK_NULL_HANDLE;
    VkDeviceMemory atlas_mem = VK_NULL_HANDLE;
    VkImageView atlas_view = VK_NULL_HANDLE;
    VkImage white_image = VK_NULL_HANDLE;
    VkDeviceMemory white_mem = VK_NULL_HANDLE;
    VkImageView white_view = VK_NULL_HANDLE;
    int atlas_w_ = 0, atlas_h_ = 0;
    Frame frames[kFramesInFlight];
    int frame_index = 0;
    uint32_t image_index = 0;
    bool swapchain_dirty_ = true;
    bool need_texture_upload_ = true;
    int width_ = 1, height_ = 1;

    void shutdown();
    bool create_swapchain_resources();
    void destroy_swapchain_resources();
    bool ensure_atlas(const AtlasTexture& atlas);
    bool ensure_white();
    bool ensure_buffers(Frame& f, size_t vbytes, size_t ibytes);
};

// ------------------------------------------------------------- helpers -----
bool find_memory_type(VkPhysicalDevice gpu, uint32_t type_bits, VkMemoryPropertyFlags props,
                      uint32_t* out_index) {
    VkPhysicalDeviceMemoryProperties mem{};
    vkGetPhysicalDeviceMemoryProperties_(gpu, &mem);
    for (uint32_t i = 0; i < mem.memoryTypeCount; ++i) {
        if ((type_bits & (1u << i)) && (mem.memoryTypes[i].propertyFlags & props) == props) {
            *out_index = i;
            return true;
        }
    }
    return false;
}

// Physical device + queue family selection.
bool pick_device(VkInstance instance, VkSurfaceKHR surface, VkPhysicalDevice* out_gpu,
                 uint32_t* out_family) {
    uint32_t count = 0;
    vkEnumeratePhysicalDevices_(instance, &count, nullptr);
    std::vector<VkPhysicalDevice> gpus(count);
    vkEnumeratePhysicalDevices_(instance, &count, gpus.data());
    for (VkPhysicalDevice gpu : gpus) {
        uint32_t qcount = 0;
        vkGetPhysicalDeviceQueueFamilyProperties_(gpu, &qcount, nullptr);
        std::vector<VkQueueFamilyProperties> qprops(qcount);
        vkGetPhysicalDeviceQueueFamilyProperties_(gpu, &qcount, qprops.data());
        for (uint32_t i = 0; i < qcount; ++i) {
            VkBool32 present = VK_FALSE;
            vkGetPhysicalDeviceSurfaceSupportKHR_(gpu, i, surface, &present);
            if ((qprops[i].queueFlags & VK_QUEUE_GRAPHICS_BIT) && present) {
                *out_gpu = gpu;
                *out_family = i;
                return true;
            }
        }
    }
    return false;
}

} // namespace

// ------------------------------------------------------------ rendering ----
bool VkDeviceImpl::ensure_buffers(Frame& f, size_t vbytes, size_t ibytes) {
    auto make_buffer = [&](size_t bytes, VkBuffer* buf, VkDeviceMemory* mem, void** map) {
        VkBufferCreateInfo info{};
        info.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
        info.size = bytes;
        info.usage = VK_BUFFER_USAGE_VERTEX_BUFFER_BIT | VK_BUFFER_USAGE_INDEX_BUFFER_BIT;
        info.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
        if (vkCreateBuffer_(device, &info, nullptr, buf) != VK_SUCCESS) {
            return false;
        }
        VkMemoryRequirements req{};
        vkGetBufferMemoryRequirements_(device, *buf, &req);
        uint32_t index = 0;
        if (!find_memory_type(gpu, req.memoryTypeBits,
                              VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT |
                                  VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
                              &index)) {
            return false;
        }
        VkMemoryAllocateInfo alloc{};
        alloc.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
        alloc.allocationSize = req.size;
        alloc.memoryTypeIndex = index;
        if (vkAllocateMemory_(device, &alloc, nullptr, mem) != VK_SUCCESS) {
            return false;
        }
        if (vkBindBufferMemory_(device, *buf, *mem, 0) != VK_SUCCESS) {
            return false;
        }
        return vkMapMemory_(device, *mem, 0, bytes, 0, map) == VK_SUCCESS;
    };
    if (f.vbo && f.vbo_size < vbytes) {
        vkDestroyBuffer_(device, f.vbo, nullptr);
        vkFreeMemory_(device, f.vbo_mem, nullptr);
        f.vbo = VK_NULL_HANDLE;
    }
    if (f.ibo && f.ibo_size < ibytes) {
        vkDestroyBuffer_(device, f.ibo, nullptr);
        vkFreeMemory_(device, f.ibo_mem, nullptr);
        f.ibo = VK_NULL_HANDLE;
    }
    if (!f.vbo) {
        f.vbo_size = vbytes < (1u << 16) ? (1u << 16) : vbytes;
        if (!make_buffer(f.vbo_size, &f.vbo, &f.vbo_mem, &f.vbo_map)) {
            return false;
        }
    }
    if (!f.ibo) {
        f.ibo_size = ibytes < (1u << 16) ? (1u << 16) : ibytes;
        if (!make_buffer(f.ibo_size, &f.ibo, &f.ibo_mem, &f.ibo_map)) {
            return false;
        }
    }
    return true;
}

bool VkDeviceImpl::ensure_white() {
    if (white_view) {
        return true;
    }
    // 1x1 white texture for solid fills (texture id 0).  Keep in sync with
    // the white fallback in ensure_atlas and the GL backend's white texture.
    static const uint8_t kWhite[4] = {255, 255, 255, 255};

    VkImageCreateInfo img{};
    img.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
    img.imageType = VK_IMAGE_TYPE_2D;
    img.format = VK_FORMAT_R8G8B8A8_UNORM;
    img.extent = {1, 1, 1};
    img.mipLevels = 1;
    img.arrayLayers = 1;
    img.samples = VK_SAMPLE_COUNT_1_BIT;
    img.tiling = VK_IMAGE_TILING_OPTIMAL;
    img.usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
    img.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    if (vkCreateImage_(device, &img, nullptr, &white_image) != VK_SUCCESS) {
        return false;
    }
    VkMemoryRequirements req{};
    vkGetImageMemoryRequirements_(device, white_image, &req);
    uint32_t index = 0;
    if (!find_memory_type(gpu, req.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT,
                          &index)) {
        return false;
    }
    VkMemoryAllocateInfo alloc{};
    alloc.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    alloc.allocationSize = req.size;
    alloc.memoryTypeIndex = index;
    if (vkAllocateMemory_(device, &alloc, nullptr, &white_mem) != VK_SUCCESS ||
        vkBindImageMemory_(device, white_image, white_mem, 0) != VK_SUCCESS) {
        return false;
    }

    // Staging upload.
    VkBuffer staging = VK_NULL_HANDLE;
    VkDeviceMemory staging_mem = VK_NULL_HANDLE;
    VkBufferCreateInfo binfo{};
    binfo.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
    binfo.size = 4;
    binfo.usage = VK_BUFFER_USAGE_TRANSFER_SRC_BIT;
    binfo.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    if (vkCreateBuffer_(device, &binfo, nullptr, &staging) != VK_SUCCESS) {
        return false;
    }
    vkGetBufferMemoryRequirements_(device, staging, &req);
    if (!find_memory_type(gpu, req.memoryTypeBits,
                          VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT |
                              VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
                          &index)) {
        vkDestroyBuffer_(device, staging, nullptr);
        return false;
    }
    alloc.allocationSize = req.size;
    alloc.memoryTypeIndex = index;
    if (vkAllocateMemory_(device, &alloc, nullptr, &staging_mem) != VK_SUCCESS) {
        vkDestroyBuffer_(device, staging, nullptr);
        return false;
    }
    vkBindBufferMemory_(device, staging, staging_mem, 0);
    void* mapped = nullptr;
    vkMapMemory_(device, staging_mem, 0, 4, 0, &mapped);
    std::memcpy(mapped, kWhite, 4);
    vkUnmapMemory_(device, staging_mem);

    VkCommandBuffer cmd = VK_NULL_HANDLE;
    VkCommandBufferAllocateInfo cai{};
    cai.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
    cai.commandPool = cmd_pool;
    cai.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    cai.commandBufferCount = 1;
    vkAllocateCommandBuffers_(device, &cai, &cmd);
    VkCommandBufferBeginInfo begin{};
    begin.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
    begin.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    vkBeginCommandBuffer_(cmd, &begin);

    VkImageMemoryBarrier barrier{};
    barrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
    barrier.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    barrier.newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
    barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barrier.image = white_image;
    barrier.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
    barrier.srcAccessMask = 0;
    barrier.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
    vkCmdPipelineBarrier_(cmd, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,
                          VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, nullptr, 0, nullptr, 1,
                          &barrier);

    VkBufferImageCopy copy{};
    copy.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
    copy.imageExtent = {1, 1, 1};
    vkCmdCopyBufferToImage_(cmd, staging, white_image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                            1, &copy);

    barrier.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
    barrier.newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    barrier.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
    barrier.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
    vkCmdPipelineBarrier_(cmd, VK_PIPELINE_STAGE_TRANSFER_BIT,
                          VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, 0, 0, nullptr, 0, nullptr,
                          1, &barrier);
    vkEndCommandBuffer_(cmd);

    VkSubmitInfo submit{};
    submit.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
    submit.commandBufferCount = 1;
    submit.pCommandBuffers = &cmd;
    vkQueueSubmit_(queue, 1, &submit, VK_NULL_HANDLE);
    vkQueueWaitIdle_(queue);
    vkFreeCommandBuffers_(device, cmd_pool, 1, &cmd);
    vkDestroyBuffer_(device, staging, nullptr);
    vkFreeMemory_(device, staging_mem, nullptr);

    VkImageViewCreateInfo vci{};
    vci.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
    vci.image = white_image;
    vci.viewType = VK_IMAGE_VIEW_TYPE_2D;
    vci.format = VK_FORMAT_R8G8B8A8_UNORM;
    vci.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
    if (vkCreateImageView_(device, &vci, nullptr, &white_view) != VK_SUCCESS) {
        return false;
    }
    VkDescriptorImageInfo dii{};
    dii.sampler = sampler;
    dii.imageView = white_view;
    dii.imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    VkWriteDescriptorSet write{};
    write.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    write.dstSet = dset_white;
    write.dstBinding = 0;
    write.descriptorCount = 1;
    write.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    write.pImageInfo = &dii;
    vkUpdateDescriptorSets_(device, 1, &write, 0, nullptr);
    return true;
}

bool VkDeviceImpl::ensure_atlas(const AtlasTexture& atlas) {
    // The engine always has a font atlas; fall back to a 1x1 white texture
    // so the descriptor set is always valid.
    static const uint8_t kWhite[4] = {255, 255, 255, 255};
    const AtlasTexture fallback{kWhite, 1, 1};
    if (!atlas.rgba || atlas.width <= 0 || atlas.height <= 0) {
        if (atlas_image && !need_texture_upload_) {
            return true;
        }
        return ensure_atlas(fallback);
    }
    if (atlas_image && atlas_w_ == atlas.width && atlas_h_ == atlas.height &&
        !need_texture_upload_) {
        return true;
    }
    if (vkDeviceWaitIdle_) {
        vkDeviceWaitIdle_(device);
    }
    if (atlas_view) {
        vkDestroyImageView_(device, atlas_view, nullptr);
        atlas_view = VK_NULL_HANDLE;
    }
    if (atlas_image) {
        vkDestroyImage_(device, atlas_image, nullptr);
        vkFreeMemory_(device, atlas_mem, nullptr);
        atlas_image = VK_NULL_HANDLE;
    }

    VkImageCreateInfo img{};

    img.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
    img.imageType = VK_IMAGE_TYPE_2D;
    img.format = VK_FORMAT_R8G8B8A8_UNORM;
    img.extent = {uint32_t(atlas.width), uint32_t(atlas.height), 1};
    img.mipLevels = 1;
    img.arrayLayers = 1;
    img.samples = VK_SAMPLE_COUNT_1_BIT;
    img.tiling = VK_IMAGE_TILING_OPTIMAL;
    img.usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
    img.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    if (vkCreateImage_(device, &img, nullptr, &atlas_image) != VK_SUCCESS) {
        return false;
    }
    VkMemoryRequirements req{};
    vkGetImageMemoryRequirements_(device, atlas_image, &req);
    uint32_t index = 0;
    if (!find_memory_type(gpu, req.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT,
                          &index)) {
        return false;
    }
    VkMemoryAllocateInfo alloc{};
    alloc.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    alloc.allocationSize = req.size;
    alloc.memoryTypeIndex = index;
    if (vkAllocateMemory_(device, &alloc, nullptr, &atlas_mem) != VK_SUCCESS ||
        vkBindImageMemory_(device, atlas_image, atlas_mem, 0) != VK_SUCCESS) {
        return false;
    }

    // Staging upload.
    VkBuffer staging = VK_NULL_HANDLE;
    VkDeviceMemory staging_mem = VK_NULL_HANDLE;
    const VkDeviceSize bytes =
        VkDeviceSize(atlas.width) * VkDeviceSize(atlas.height) * 4;
    VkBufferCreateInfo binfo{};
    binfo.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
    binfo.size = bytes;
    binfo.usage = VK_BUFFER_USAGE_TRANSFER_SRC_BIT;
    binfo.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    if (vkCreateBuffer_(device, &binfo, nullptr, &staging) != VK_SUCCESS) {
        return false;
    }
    vkGetBufferMemoryRequirements_(device, staging, &req);
    if (!find_memory_type(gpu, req.memoryTypeBits,
                          VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT |
                              VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
                          &index)) {
        vkDestroyBuffer_(device, staging, nullptr);
        return false;
    }
    alloc.allocationSize = req.size;
    alloc.memoryTypeIndex = index;
    if (vkAllocateMemory_(device, &alloc, nullptr, &staging_mem) != VK_SUCCESS) {
        vkDestroyBuffer_(device, staging, nullptr);
        return false;
    }
    vkBindBufferMemory_(device, staging, staging_mem, 0);
    void* mapped = nullptr;
    vkMapMemory_(device, staging_mem, 0, bytes, 0, &mapped);
    std::memcpy(mapped, atlas.rgba, size_t(bytes));
    vkUnmapMemory_(device, staging_mem);

    // One-shot command buffer for the copy.
    VkCommandBuffer cmd = VK_NULL_HANDLE;
    VkCommandBufferAllocateInfo cai{};
    cai.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
    cai.commandPool = cmd_pool;
    cai.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    cai.commandBufferCount = 1;
    vkAllocateCommandBuffers_(device, &cai, &cmd);
    VkCommandBufferBeginInfo begin{};
    begin.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
    begin.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    vkBeginCommandBuffer_(cmd, &begin);

    VkImageMemoryBarrier barrier{};

    barrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
    barrier.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    barrier.newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
    barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barrier.image = atlas_image;
    barrier.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
    barrier.srcAccessMask = 0;
    barrier.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
    vkCmdPipelineBarrier_(cmd, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,
                          VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, nullptr, 0, nullptr, 1,
                          &barrier);

    VkBufferImageCopy copy{};
    copy.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
    copy.imageExtent = {uint32_t(atlas.width), uint32_t(atlas.height), 1};
    vkCmdCopyBufferToImage_(cmd, staging, atlas_image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                            1, &copy);

    barrier.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
    barrier.newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    barrier.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
    barrier.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
    vkCmdPipelineBarrier_(cmd, VK_PIPELINE_STAGE_TRANSFER_BIT,
                          VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, 0, 0, nullptr, 0, nullptr,
                          1, &barrier);
    vkEndCommandBuffer_(cmd);

    VkSubmitInfo submit{};

    submit.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
    submit.commandBufferCount = 1;
    submit.pCommandBuffers = &cmd;
    vkQueueSubmit_(queue, 1, &submit, VK_NULL_HANDLE);
    vkQueueWaitIdle_(queue);
    vkFreeCommandBuffers_(device, cmd_pool, 1, &cmd);
    vkDestroyBuffer_(device, staging, nullptr);
    vkFreeMemory_(device, staging_mem, nullptr);

    VkImageViewCreateInfo vci{};

    vci.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
    vci.image = atlas_image;
    vci.viewType = VK_IMAGE_VIEW_TYPE_2D;
    vci.format = VK_FORMAT_R8G8B8A8_UNORM;
    vci.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
    if (vkCreateImageView_(device, &vci, nullptr, &atlas_view) != VK_SUCCESS) {
        return false;
    }
    VkDescriptorImageInfo dii{};
    dii.sampler = sampler;
    dii.imageView = atlas_view;
    dii.imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    VkWriteDescriptorSet write{};
    write.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    write.dstSet = dset;
    write.dstBinding = 0;
    write.descriptorCount = 1;
    write.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    write.pImageInfo = &dii;
    vkUpdateDescriptorSets_(device, 1, &write, 0, nullptr);

    atlas_w_ = atlas.width;
    atlas_h_ = atlas.height;
    need_texture_upload_ = false;
    return true;
}

bool VkDeviceImpl::render(const r::DrawList& list, const AtlasTexture& atlas, float scale,
                          Color clear) {
    if (swapchain_dirty_) {
        if (vkDeviceWaitIdle_) {
            vkDeviceWaitIdle_(device);
        }
        destroy_swapchain_resources();
        if (!create_swapchain_resources()) {
            return false;
        }
        swapchain_dirty_ = false;
    }
    if (!ensure_atlas(atlas)) {
        return false;
    }
    Frame& f = frames[frame_index];
    vkWaitForFences_(device, 1, &f.in_flight, VK_TRUE, UINT64_MAX);

    VkResult acq =
        vkAcquireNextImageKHR_(device, swapchain, UINT64_MAX, f.image_available,
                               VK_NULL_HANDLE, &image_index);
    if (acq == VK_ERROR_OUT_OF_DATE_KHR) {
        swapchain_dirty_ = true;
        return true;
    }
    if (acq != VK_SUCCESS && acq != VK_SUBOPTIMAL_KHR) {
        return false;
    }
    vkResetFences_(device, 1, &f.in_flight);

    const size_t vbytes = list.vertices.size() * sizeof(r::Vertex);
    const size_t ibytes = list.indices.size() * sizeof(uint16_t);
    if (!ensure_buffers(f, vbytes, ibytes)) {
        return false;
    }
    std::memcpy(f.vbo_map, list.vertices.data(), vbytes);
    std::memcpy(f.ibo_map, list.indices.data(), ibytes);

    vkResetCommandBuffer_(f.cmd, 0);
    VkCommandBufferBeginInfo begin{};
    begin.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
    vkBeginCommandBuffer_(f.cmd, &begin);

    VkClearValue clear_value{};
    clear_value.color.float32[0] = clear.r;
    clear_value.color.float32[1] = clear.g;
    clear_value.color.float32[2] = clear.b;
    clear_value.color.float32[3] = 1.0f;
    VkRenderPassBeginInfo rp{};
    rp.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO;
    rp.renderPass = render_pass;
    rp.framebuffer = framebuffers[image_index];
    rp.renderArea.extent = extent;
    rp.clearValueCount = 1;
    rp.pClearValues = &clear_value;
    vkCmdBeginRenderPass_(f.cmd, &rp, VK_SUBPASS_CONTENTS_INLINE);
    vkCmdBindPipeline_(f.cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline);

    VkViewport vp{};
    vp.width = float(extent.width);
    vp.height = float(extent.height);
    vp.minDepth = 0.0f;
    vp.maxDepth = 1.0f;
    vkCmdSetViewport_(f.cmd, 0, 1, &vp);

    // Vertex transform (0..16) + post effect (16..32) + resolution (32..48).
    const float push[12] = {2.0f * scale / float(width_),
                            2.0f * scale / float(height_),
                            -1.0f,
                            -1.0f,
                            float(list.post_effect_id),
                            list.post_effect_strength,
                            list.post_effect_time,
                            0.0f,
                            float(width_),
                            float(height_),
                            0.0f,
                            0.0f};
    vkCmdPushConstants_(f.cmd, pipeline_layout,
                        VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0,
                        sizeof(push), push);

    VkDeviceSize offset = 0;    vkCmdBindVertexBuffers_(f.cmd, 0, 1, &f.vbo, &offset);
    vkCmdBindIndexBuffer_(f.cmd, f.ibo, 0, VK_INDEX_TYPE_UINT16);
    if (!ensure_white()) {
        return false;
    }

    // Scissor state cache: adjacent batches often share the clip rect.
    bool has_scissor = false;
    VkRect2D last_scissor{};
    // Texture state cache: solid fills use the white set, text uses the atlas.
    VkDescriptorSet bound_set = VK_NULL_HANDLE;
    for (const r::DrawCmd& cmd : list.commands) {
        if (cmd.index_count == 0) {
            continue;
        }
        // Clamp to the framebuffer extent (validation + robustness).
        const int32_t sx = int32_t(cmd.clip_rect.x * scale);
        const int32_t sy = int32_t(cmd.clip_rect.y * scale);
        const int32_t sw = int32_t(cmd.clip_rect.width * scale);
        const int32_t sh = int32_t(cmd.clip_rect.height * scale);
        VkRect2D scissor{};
        scissor.offset = {std::max(0, sx), std::max(0, sy)};
        scissor.extent = {uint32_t(std::max(0, sw)), uint32_t(std::max(0, sh))};
        if (scissor.offset.x + scissor.extent.width > extent.width) {
            scissor.extent.width =
                scissor.offset.x < int32_t(extent.width)
                    ? extent.width - uint32_t(scissor.offset.x)
                    : 0;
        }
        if (scissor.offset.y + scissor.extent.height > extent.height) {
            scissor.extent.height =
                scissor.offset.y < int32_t(extent.height)
                    ? extent.height - uint32_t(scissor.offset.y)
                    : 0;
        }
        if (!has_scissor ||
            scissor.offset.x != last_scissor.offset.x ||
            scissor.offset.y != last_scissor.offset.y ||
            scissor.extent.width != last_scissor.extent.width ||
            scissor.extent.height != last_scissor.extent.height) {
            vkCmdSetScissor_(f.cmd, 0, 1, &scissor);
            last_scissor = scissor;
            has_scissor = true;
        }
        // Per-batch texture: solid quads must sample white, not the atlas
        // (sampling the atlas here renders fills as glyph garbage).
        const VkDescriptorSet want =
            cmd.texture_id == r::kTextureIdFontAtlas ? dset : dset_white;
        if (want != bound_set) {
            vkCmdBindDescriptorSets_(f.cmd, VK_PIPELINE_BIND_POINT_GRAPHICS,
                                     pipeline_layout, 0, 1, &want, 0, nullptr);
            bound_set = want;
        }
        vkCmdDrawIndexed_(f.cmd, cmd.index_count, 1, cmd.index_offset, 0, 0);
    }

    vkCmdEndRenderPass_(f.cmd);
    vkEndCommandBuffer_(f.cmd);

    VkPipelineStageFlags wait_stage = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
    VkSubmitInfo submit{};
    submit.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
    submit.waitSemaphoreCount = 1;
    submit.pWaitSemaphores = &f.image_available;
    submit.pWaitDstStageMask = &wait_stage;
    submit.commandBufferCount = 1;
    submit.pCommandBuffers = &f.cmd;
    submit.signalSemaphoreCount = 1;
    submit.pSignalSemaphores = &f.render_finished;
    if (vkQueueSubmit_(queue, 1, &submit, f.in_flight) != VK_SUCCESS) {
        return false;
    }
    return true;
}

bool VkDeviceImpl::present() {
    Frame& f = frames[frame_index];
    VkPresentInfoKHR info{};
    info.sType = VK_STRUCTURE_TYPE_PRESENT_INFO_KHR;
    info.waitSemaphoreCount = 1;
    info.pWaitSemaphores = &f.render_finished;
    info.swapchainCount = 1;
    info.pSwapchains = &swapchain;
    info.pImageIndices = &image_index;
    VkResult res = vkQueuePresentKHR_(queue, &info);
    if (res == VK_ERROR_OUT_OF_DATE_KHR || res == VK_SUBOPTIMAL_KHR) {
        swapchain_dirty_ = true;
    } else if (res != VK_SUCCESS) {
        return false;
    }
    frame_index = (frame_index + 1) % kFramesInFlight;
    return true;
}

void VkDeviceImpl::destroy_swapchain_resources() {
    for (VkFramebuffer fb : framebuffers) {
        vkDestroyFramebuffer_(device, fb, nullptr);
    }
    framebuffers.clear();
    for (VkImageView v : image_views) {
        vkDestroyImageView_(device, v, nullptr);
    }
    image_views.clear();
    if (swapchain) {
        vkDestroySwapchainKHR_(device, swapchain, nullptr);
        swapchain = VK_NULL_HANDLE;
    }
}

bool VkDeviceImpl::create_swapchain_resources() {
    VkSurfaceCapabilitiesKHR caps{};
    vkGetPhysicalDeviceSurfaceCapabilitiesKHR_(gpu, surface, &caps);
    uint32_t fmt_count = 0;
    vkGetPhysicalDeviceSurfaceFormatsKHR_(gpu, surface, &fmt_count, nullptr);
    std::vector<VkSurfaceFormatKHR> formats(fmt_count);
    vkGetPhysicalDeviceSurfaceFormatsKHR_(gpu, surface, &fmt_count, formats.data());
    VkSurfaceFormatKHR chosen = formats[0];
    for (const VkSurfaceFormatKHR& f : formats) {
        if (f.format == VK_FORMAT_B8G8R8A8_UNORM || f.format == VK_FORMAT_R8G8B8A8_UNORM) {
            chosen = f;
            break;
        }
    }
    format = chosen.format;

    extent = caps.currentExtent;
    if (extent.width == UINT32_MAX) {
        extent.width = uint32_t(width_);
        extent.height = uint32_t(height_);
    }
    extent.width = extent.width < caps.minImageExtent.width
                       ? caps.minImageExtent.width
                       : extent.width;
    extent.height = extent.height < caps.minImageExtent.height
                        ? caps.minImageExtent.height
                        : extent.height;
    if (caps.maxImageExtent.width && extent.width > caps.maxImageExtent.width) {
        extent.width = caps.maxImageExtent.width;
    }
    if (caps.maxImageExtent.height && extent.height > caps.maxImageExtent.height) {
        extent.height = caps.maxImageExtent.height;
    }

    uint32_t image_count = caps.minImageCount + 1;
    if (caps.maxImageCount > 0 && image_count > caps.maxImageCount) {
        image_count = caps.maxImageCount;
    }
    VkSwapchainCreateInfoKHR info{};
    info.sType = VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR;
    info.surface = surface;
    info.minImageCount = image_count;
    info.imageFormat = format;
    info.imageColorSpace = chosen.colorSpace;
    info.imageExtent = extent;
    info.imageArrayLayers = 1;
    info.imageUsage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;
    info.imageSharingMode = VK_SHARING_MODE_EXCLUSIVE;
    info.preTransform = caps.currentTransform;
    info.compositeAlpha = VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR;
    info.presentMode = VK_PRESENT_MODE_FIFO_KHR;
    info.clipped = VK_TRUE;
    if (vkCreateSwapchainKHR_(device, &info, nullptr, &swapchain) != VK_SUCCESS) {
        return false;
    }
    uint32_t count = 0;
    vkGetSwapchainImagesKHR_(device, swapchain, &count, nullptr);
    images.resize(count);
    vkGetSwapchainImagesKHR_(device, swapchain, &count, images.data());
    image_views.resize(count);
    framebuffers.resize(count);
    for (uint32_t i = 0; i < count; ++i) {
        VkImageViewCreateInfo vci{};
        vci.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
        vci.image = images[i];
        vci.viewType = VK_IMAGE_VIEW_TYPE_2D;
        vci.format = format;
        vci.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
        if (vkCreateImageView_(device, &vci, nullptr, &image_views[i]) != VK_SUCCESS) {
            return false;
        }
        VkFramebufferCreateInfo fbi{};
        fbi.sType = VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO;
        fbi.renderPass = render_pass;
        fbi.attachmentCount = 1;
        fbi.pAttachments = &image_views[i];
        fbi.width = extent.width;
        fbi.height = extent.height;
        fbi.layers = 1;
        if (vkCreateFramebuffer_(device, &fbi, nullptr, &framebuffers[i]) != VK_SUCCESS) {
            return false;
        }
    }
    return true;
}

void VkDeviceImpl::shutdown() {
    if (device && vkDeviceWaitIdle_) {
        vkDeviceWaitIdle_(device);
    }
    if (device && vkDestroyDevice_) {
        destroy_swapchain_resources();
        for (Frame& f : frames) {
            if (f.vbo && vkDestroyBuffer_) {
                vkDestroyBuffer_(device, f.vbo, nullptr);
                vkFreeMemory_(device, f.vbo_mem, nullptr);
            }
            if (f.ibo && vkDestroyBuffer_) {
                vkDestroyBuffer_(device, f.ibo, nullptr);
                vkFreeMemory_(device, f.ibo_mem, nullptr);
            }
            if (f.image_available && vkDestroySemaphore_) {
                vkDestroySemaphore_(device, f.image_available, nullptr);
            }
            if (f.render_finished && vkDestroySemaphore_) {
                vkDestroySemaphore_(device, f.render_finished, nullptr);
            }
            if (f.in_flight && vkDestroyFence_) {
                vkDestroyFence_(device, f.in_flight, nullptr);
            }
        }
        if (atlas_view && vkDestroyImageView_) {
            vkDestroyImageView_(device, atlas_view, nullptr);
        }
        if (atlas_image && vkDestroyImage_) {
            vkDestroyImage_(device, atlas_image, nullptr);
            vkFreeMemory_(device, atlas_mem, nullptr);
        }
        if (white_view && vkDestroyImageView_) {
            vkDestroyImageView_(device, white_view, nullptr);
        }
        if (white_image && vkDestroyImage_) {
            vkDestroyImage_(device, white_image, nullptr);
            vkFreeMemory_(device, white_mem, nullptr);
        }
        if (sampler && vkDestroySampler_) {
            vkDestroySampler_(device, sampler, nullptr);
        }
        if (pipeline && vkDestroyPipeline_) {
            vkDestroyPipeline_(device, pipeline, nullptr);
        }
        if (pipeline_layout && vkDestroyPipelineLayout_) {
            vkDestroyPipelineLayout_(device, pipeline_layout, nullptr);
        }
        if (dpool && vkDestroyDescriptorPool_) {
            vkDestroyDescriptorPool_(device, dpool, nullptr);
        }
        if (dsl && vkDestroyDescriptorSetLayout_) {
            vkDestroyDescriptorSetLayout_(device, dsl, nullptr);
        }
        if (render_pass && vkDestroyRenderPass_) {
            vkDestroyRenderPass_(device, render_pass, nullptr);
        }
        if (cmd_pool && vkDestroyCommandPool_) {
            vkDestroyCommandPool_(device, cmd_pool, nullptr);
        }
        vkDestroyDevice_(device, nullptr);
    }
    if (instance && vkDestroyInstance_) {
        if (surface && vkDestroySurfaceKHR_) {
            vkDestroySurfaceKHR_(instance, surface, nullptr);
        }
        vkDestroyInstance_(instance, nullptr);
    }
}

// ------------------------------------------------------------- factory -----
std::unique_ptr<Device> create_device_vk(void* native_display, void* native_window,
                                         int width, int height) {
    if (!native_window) {
        return nullptr; // no window: no swapchain (do not crash)
    }
    if (!load_vulkan()) {
        return nullptr;
    }
    auto dev = std::make_unique<VkDeviceImpl>();
    dev->width_ = width > 0 ? width : 1;
    dev->height_ = height > 0 ? height : 1;

    const char* inst_exts[3] = {VK_KHR_SURFACE_EXTENSION_NAME,
#if defined(_WIN32)
                                VK_KHR_WIN32_SURFACE_EXTENSION_NAME,
#else
                                VK_KHR_XLIB_SURFACE_EXTENSION_NAME,
#endif
                                nullptr};
    VkApplicationInfo app{};
    app.sType = VK_STRUCTURE_TYPE_APPLICATION_INFO;
    app.pApplicationName = "prismgui";
    app.apiVersion = VK_API_VERSION_1_1;
    VkInstanceCreateInfo ici{};
    ici.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO;
    ici.pApplicationInfo = &app;
    ici.enabledExtensionCount = 2;
    ici.ppEnabledExtensionNames = inst_exts;
    if (vkCreateInstance_(&ici, nullptr, &dev->instance) != VK_SUCCESS) {
        PRISM_LOG_WARN("vk: instance creation failed");
        return nullptr;
    }
    if (!load_instance_level(dev->instance)) {
        return nullptr;
    }

#if defined(_WIN32)
    (void)native_display;
    VkWin32SurfaceCreateInfoKHR sci{};
    sci.sType = VK_STRUCTURE_TYPE_WIN32_SURFACE_CREATE_INFO_KHR;
    sci.hinstance = GetModuleHandleW(nullptr);
    sci.hwnd = static_cast<HWND>(native_window);
    if (vkCreateWin32SurfaceKHR_(dev->instance, &sci, nullptr, &dev->surface) !=
        VK_SUCCESS) {
        return nullptr;
    }
#else
    VkXlibSurfaceCreateInfoKHR sci{};
    sci.sType = VK_STRUCTURE_TYPE_XLIB_SURFACE_CREATE_INFO_KHR;
    sci.dpy = static_cast<Display*>(native_display);
    sci.window = reinterpret_cast<::Window>(native_window);
    if (vkCreateXlibSurfaceKHR_(dev->instance, &sci, nullptr, &dev->surface) !=
        VK_SUCCESS) {
        return nullptr;
    }
#endif

    if (!pick_device(dev->instance, dev->surface, &dev->gpu, &dev->queue_family)) {
        return nullptr;
    }
    const float priority = 1.0f;
    VkDeviceQueueCreateInfo qci{};
    qci.sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO;
    qci.queueFamilyIndex = dev->queue_family;
    qci.queueCount = 1;
    qci.pQueuePriorities = &priority;
    const char* dev_exts[] = {VK_KHR_SWAPCHAIN_EXTENSION_NAME};
    VkDeviceCreateInfo dci{};
    dci.sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO;
    dci.queueCreateInfoCount = 1;
    dci.pQueueCreateInfos = &qci;
    dci.enabledExtensionCount = 1;
    dci.ppEnabledExtensionNames = dev_exts;
    if (vkCreateDevice_(dev->gpu, &dci, nullptr, &dev->device) != VK_SUCCESS) {
        return nullptr;
    }
    vkGetDeviceQueue_(dev->device, dev->queue_family, 0, &dev->queue);

    // Render pass: clear -> present.
    VkAttachmentDescription color{};
    color.format = VK_FORMAT_B8G8R8A8_UNORM;
    color.samples = VK_SAMPLE_COUNT_1_BIT;
    color.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
    color.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    color.stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
    color.stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
    color.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    color.finalLayout = VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;
    VkAttachmentReference color_ref{0, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL};
    VkSubpassDescription subpass{};
    subpass.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
    subpass.colorAttachmentCount = 1;
    subpass.pColorAttachments = &color_ref;
    VkRenderPassCreateInfo rpci{};
    rpci.sType = VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO;
    rpci.attachmentCount = 1;
    rpci.pAttachments = &color;
    rpci.subpassCount = 1;
    rpci.pSubpasses = &subpass;
    if (vkCreateRenderPass_(dev->device, &rpci, nullptr, &dev->render_pass) != VK_SUCCESS) {
        return nullptr;
    }

    // Pipeline.
    VkShaderModule vs = VK_NULL_HANDLE, fs = VK_NULL_HANDLE;
    VkShaderModuleCreateInfo smci{};
    smci.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO;
    smci.codeSize = PRISM_VERT_SPV_H_SIZE;
    smci.pCode = reinterpret_cast<const uint32_t*>(PRISM_VERT_SPV_H);
    if (vkCreateShaderModule_(dev->device, &smci, nullptr, &vs) != VK_SUCCESS) {
        return nullptr;
    }
    smci.codeSize = PRISM_FRAG_SPV_H_SIZE;
    smci.pCode = reinterpret_cast<const uint32_t*>(PRISM_FRAG_SPV_H);
    if (vkCreateShaderModule_(dev->device, &smci, nullptr, &fs) != VK_SUCCESS) {
        return nullptr;
    }
    VkPipelineShaderStageCreateInfo stages[2]{};
    stages[0].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    stages[0].stage = VK_SHADER_STAGE_VERTEX_BIT;
    stages[0].module = vs;
    stages[0].pName = "main";
    stages[1].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    stages[1].stage = VK_SHADER_STAGE_FRAGMENT_BIT;
    stages[1].module = fs;
    stages[1].pName = "main";

    VkVertexInputBindingDescription binding{0, sizeof(r::Vertex), VK_VERTEX_INPUT_RATE_VERTEX};
    VkVertexInputAttributeDescription attrs[3] = {
        {0, 0, VK_FORMAT_R32G32_SFLOAT, 0},
        {1, 0, VK_FORMAT_R32G32_SFLOAT, uint32_t(sizeof(float) * 2)},
        // Color::to_u32() is 0xRRGGBBAA.  Packed as A8B8G8R8 the attribute
        // yields (a,b,g,r); the shared vertex shader swizzles back with
        // a_color.wzyx — keep in sync with shaders/prism.vert.
        {2, 0, VK_FORMAT_A8B8G8R8_UNORM_PACK32, uint32_t(sizeof(float) * 4)},
    };
    VkPipelineVertexInputStateCreateInfo vin{};
    vin.sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO;
    vin.vertexBindingDescriptionCount = 1;
    vin.pVertexBindingDescriptions = &binding;
    vin.vertexAttributeDescriptionCount = 3;
    vin.pVertexAttributeDescriptions = attrs;

    VkPipelineInputAssemblyStateCreateInfo ia{};
    ia.sType = VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO;
    ia.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;

    VkPipelineViewportStateCreateInfo vp{};
    vp.sType = VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO;
    vp.viewportCount = 1;
    vp.scissorCount = 1;

    VkPipelineRasterizationStateCreateInfo rs{};
    rs.sType = VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO;
    rs.polygonMode = VK_POLYGON_MODE_FILL;
    rs.cullMode = VK_CULL_MODE_NONE;
    rs.frontFace = VK_FRONT_FACE_COUNTER_CLOCKWISE;
    rs.lineWidth = 1.0f;

    VkPipelineMultisampleStateCreateInfo ms{};
    ms.sType = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO;
    ms.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;

    VkPipelineColorBlendAttachmentState blend_att{};
    blend_att.blendEnable = VK_TRUE;
    blend_att.srcColorBlendFactor = VK_BLEND_FACTOR_SRC_ALPHA;
    blend_att.dstColorBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
    blend_att.colorBlendOp = VK_BLEND_OP_ADD;
    blend_att.srcAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
    blend_att.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
    blend_att.alphaBlendOp = VK_BLEND_OP_ADD;
    blend_att.colorWriteMask = 0xF;
    VkPipelineColorBlendStateCreateInfo blend{};
    blend.sType = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO;
    blend.attachmentCount = 1;
    blend.pAttachments = &blend_att;

    VkDynamicState dyn[2] = {VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR};
    VkPipelineDynamicStateCreateInfo dyns{};
    dyns.sType = VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO;
    dyns.dynamicStateCount = 2;
    dyns.pDynamicStates = dyn;

    // 0..16: vertex scale/translate; 16..32: effect; 32..48: resolution.
    VkPushConstantRange push_range{VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT,
                                   0, 48};
    VkPipelineLayoutCreateInfo plci{};
    plci.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
    plci.pushConstantRangeCount = 1;
    plci.pPushConstantRanges = &push_range;

    VkDescriptorSetLayoutBinding binding0{};
    binding0.binding = 0;
    binding0.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    binding0.descriptorCount = 1;
    binding0.stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
    VkDescriptorSetLayoutCreateInfo dslci{};
    dslci.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
    dslci.bindingCount = 1;
    dslci.pBindings = &binding0;
    if (vkCreateDescriptorSetLayout_(dev->device, &dslci, nullptr, &dev->dsl) !=
        VK_SUCCESS) {
        return nullptr;
    }
    plci.setLayoutCount = 1;
    plci.pSetLayouts = &dev->dsl;
    if (vkCreatePipelineLayout_(dev->device, &plci, nullptr, &dev->pipeline_layout) !=
        VK_SUCCESS) {
        return nullptr;
    }

    VkGraphicsPipelineCreateInfo gpci{};

    gpci.sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO;
    gpci.stageCount = 2;
    gpci.pStages = stages;
    gpci.pVertexInputState = &vin;
    gpci.pInputAssemblyState = &ia;
    gpci.pViewportState = &vp;
    gpci.pRasterizationState = &rs;
    gpci.pMultisampleState = &ms;
    gpci.pColorBlendState = &blend;
    gpci.pDynamicState = &dyns;
    gpci.layout = dev->pipeline_layout;
    gpci.renderPass = dev->render_pass;
    gpci.subpass = 0;
    if (vkCreateGraphicsPipelines_(dev->device, VK_NULL_HANDLE, 1, &gpci, nullptr,
                                   &dev->pipeline) != VK_SUCCESS) {
        return nullptr;
    }
    vkDestroyShaderModule_(dev->device, vs, nullptr);
    vkDestroyShaderModule_(dev->device, fs, nullptr);

    // Descriptor pool + set for the font atlas.
    VkDescriptorPoolSize pool_size{VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 2};
    VkDescriptorPoolCreateInfo dpci{};
    dpci.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
    dpci.maxSets = 2;
    dpci.poolSizeCount = 1;
    dpci.pPoolSizes = &pool_size;
    if (vkCreateDescriptorPool_(dev->device, &dpci, nullptr, &dev->dpool) != VK_SUCCESS) {
        return nullptr;
    }
    VkDescriptorSetAllocateInfo dsai{};
    dsai.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
    dsai.descriptorPool = dev->dpool;
    VkDescriptorSetLayout set_layouts[2] = {dev->dsl, dev->dsl};
    dsai.descriptorSetCount = 2;
    dsai.pSetLayouts = set_layouts;
    VkDescriptorSet sets[2] = {VK_NULL_HANDLE, VK_NULL_HANDLE};
    if (vkAllocateDescriptorSets_(dev->device, &dsai, sets) != VK_SUCCESS) {
        return nullptr;
    }
    dev->dset = sets[0];       // font atlas
    dev->dset_white = sets[1]; // solid fills
    // Placeholder 1x1 white texture so the set is always valid.
    // (Uploaded lazily by ensure_atlas on first render.)
    VkSamplerCreateInfo sci2{};
    sci2.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
    sci2.magFilter = VK_FILTER_LINEAR;
    sci2.minFilter = VK_FILTER_LINEAR;
    sci2.addressModeU = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    sci2.addressModeV = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    sci2.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    if (vkCreateSampler_(dev->device, &sci2, nullptr, &dev->sampler) != VK_SUCCESS) {
        return nullptr;
    }

    // Command pool + per-frame resources.
    VkCommandPoolCreateInfo cpci{};
    cpci.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
    cpci.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
    cpci.queueFamilyIndex = dev->queue_family;
    if (vkCreateCommandPool_(dev->device, &cpci, nullptr, &dev->cmd_pool) != VK_SUCCESS) {
        return nullptr;
    }
    for (Frame& f : dev->frames) {
        VkCommandBufferAllocateInfo cai{};
        cai.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
        cai.commandPool = dev->cmd_pool;
        cai.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
        cai.commandBufferCount = 1;
        vkAllocateCommandBuffers_(dev->device, &cai, &f.cmd);
        VkSemaphoreCreateInfo sci3{};
        sci3.sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO;
        vkCreateSemaphore_(dev->device, &sci3, nullptr, &f.image_available);
        vkCreateSemaphore_(dev->device, &sci3, nullptr, &f.render_finished);
        VkFenceCreateInfo fci{};
        fci.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
        fci.flags = VK_FENCE_CREATE_SIGNALED_BIT;
        vkCreateFence_(dev->device, &fci, nullptr, &f.in_flight);
    }
    if (!dev->create_swapchain_resources()) {
        return nullptr;
    }
    dev->swapchain_dirty_ = false;
    PRISM_LOG_INFO("vk: Vulkan device created");
    return dev;
}

} // namespace prism::gpu
