/*
 * Aster | A S T E R
 * Vulkan 1.1+ Platform GPU Backend (src/graphics/platform/vulkan/gpu_vulkan.c) | 2026-12-13
 * Dynamically loads libvulkan / libMoltenVK via vkGetInstanceProcAddr (zero link-time SDK dep).
 * Supports BGRA8 native premul render targets, staging upload/readback, lazy pipeline caching
 * across all 6 shader slots x 7 blend modes, and VK_KHR_external_memory_fd DMA-BUF import.
 * @link: https://shezw.com | @author: shezw | @email: hello@shezw.com
 */
#include "../../gpu_internal.h"
#include "gpu_vulkan_defs.h"
#include "gpu_vulkan_shaders.h"

#include <dlfcn.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef PFN_vkVoidFunction (*PFN_vkGetInstanceProcAddr)(VkInstance, const char *);
typedef PFN_vkVoidFunction (*PFN_vkGetDeviceProcAddr)(VkDevice, const char *);

typedef struct {
    void *lib;
    PFN_vkGetInstanceProcAddr GetInstanceProcAddr;
    PFN_vkGetDeviceProcAddr   GetDeviceProcAddr;

    VkResult (*CreateInstance)(const VkInstanceCreateInfo *, const void *, VkInstance *);
    void     (*DestroyInstance)(VkInstance, const void *);
    VkResult (*EnumeratePhysicalDevices)(VkInstance, uint32_t *, VkPhysicalDevice *);
    void     (*GetPhysicalDeviceProperties)(VkPhysicalDevice, VkPhysicalDeviceProperties *);
    void     (*GetPhysicalDeviceQueueFamilyProperties)(VkPhysicalDevice, uint32_t *, VkQueueFamilyProperties *);
    void     (*GetPhysicalDeviceMemoryProperties)(VkPhysicalDevice, VkPhysicalDeviceMemoryProperties *);
    VkResult (*CreateDevice)(VkPhysicalDevice, const VkDeviceCreateInfo *, const void *, VkDevice *);

    void     (*DestroyDevice)(VkDevice, const void *);
    void     (*GetDeviceQueue)(VkDevice, uint32_t, uint32_t, VkQueue *);
    VkResult (*DeviceWaitIdle)(VkDevice);
    VkResult (*AllocateMemory)(VkDevice, const VkMemoryAllocateInfo *, const void *, VkDeviceMemory *);
    void     (*FreeMemory)(VkDevice, VkDeviceMemory, const void *);
    VkResult (*MapMemory)(VkDevice, VkDeviceMemory, VkDeviceSize, VkDeviceSize, VkFlags, void **);
    void     (*UnmapMemory)(VkDevice, VkDeviceMemory);
    VkResult (*CreateBuffer)(VkDevice, const VkBufferCreateInfo *, const void *, VkBuffer *);
    void     (*DestroyBuffer)(VkDevice, VkBuffer, const void *);
    void     (*GetBufferMemoryRequirements)(VkDevice, VkBuffer, VkMemoryRequirements *);
    VkResult (*BindBufferMemory)(VkDevice, VkBuffer, VkDeviceMemory, VkDeviceSize);
    VkResult (*CreateImage)(VkDevice, const VkImageCreateInfo *, const void *, VkImage *);
    void     (*DestroyImage)(VkDevice, VkImage, const void *);
    void     (*GetImageMemoryRequirements)(VkDevice, VkImage, VkMemoryRequirements *);
    VkResult (*BindImageMemory)(VkDevice, VkImage, VkDeviceMemory, VkDeviceSize);
    VkResult (*CreateImageView)(VkDevice, const VkImageViewCreateInfo *, const void *, VkImageView *);
    void     (*DestroyImageView)(VkDevice, VkImageView, const void *);
    VkResult (*CreateSampler)(VkDevice, const VkSamplerCreateInfo *, const void *, VkSampler *);
    void     (*DestroySampler)(VkDevice, VkSampler, const void *);
    VkResult (*CreateShaderModule)(VkDevice, const VkShaderModuleCreateInfo *, const void *, VkShaderModule *);
    void     (*DestroyShaderModule)(VkDevice, VkShaderModule, const void *);
    VkResult (*CreateRenderPass)(VkDevice, const VkRenderPassCreateInfo *, const void *, VkRenderPass *);
    void     (*DestroyRenderPass)(VkDevice, VkRenderPass, const void *);
    VkResult (*CreateFramebuffer)(VkDevice, const VkFramebufferCreateInfo *, const void *, VkFramebuffer *);
    void     (*DestroyFramebuffer)(VkDevice, VkFramebuffer, const void *);
    VkResult (*CreateDescriptorSetLayout)(VkDevice, const VkDescriptorSetLayoutCreateInfo *, const void *, VkDescriptorSetLayout *);
    void     (*DestroyDescriptorSetLayout)(VkDevice, VkDescriptorSetLayout, const void *);
    VkResult (*CreatePipelineLayout)(VkDevice, const VkPipelineLayoutCreateInfo *, const void *, VkPipelineLayout *);
    void     (*DestroyPipelineLayout)(VkDevice, VkPipelineLayout, const void *);
    VkResult (*CreateGraphicsPipelines)(VkDevice, VkPipelineCache, uint32_t, const VkGraphicsPipelineCreateInfo *, const void *, VkPipeline *);
    void     (*DestroyPipeline)(VkDevice, VkPipeline, const void *);
    VkResult (*CreateDescriptorPool)(VkDevice, const VkDescriptorPoolCreateInfo *, const void *, VkDescriptorPool *);
    void     (*DestroyDescriptorPool)(VkDevice, VkDescriptorPool, const void *);
    VkResult (*AllocateDescriptorSets)(VkDevice, const VkDescriptorSetAllocateInfo *, VkDescriptorSet *);
    void     (*UpdateDescriptorSets)(VkDevice, uint32_t, const VkWriteDescriptorSet *, uint32_t, const void *);
    VkResult (*ResetDescriptorPool)(VkDevice, VkDescriptorPool, VkFlags);
    VkResult (*CreateCommandPool)(VkDevice, const VkCommandPoolCreateInfo *, const void *, VkCommandPool *);
    void     (*DestroyCommandPool)(VkDevice, VkCommandPool, const void *);
    VkResult (*AllocateCommandBuffers)(VkDevice, const VkCommandBufferAllocateInfo *, VkCommandBuffer *);
    VkResult (*BeginCommandBuffer)(VkCommandBuffer, const VkCommandBufferBeginInfo *);
    VkResult (*EndCommandBuffer)(VkCommandBuffer);
    VkResult (*ResetCommandBuffer)(VkCommandBuffer, VkFlags);
    VkResult (*CreateFence)(VkDevice, const VkFenceCreateInfo *, const void *, VkFence *);
    void     (*DestroyFence)(VkDevice, VkFence, const void *);
    VkResult (*WaitForFences)(VkDevice, uint32_t, const VkFence *, VkBool32, uint64_t);
    VkResult (*ResetFences)(VkDevice, uint32_t, const VkFence *);
    VkResult (*QueueSubmit)(VkQueue, uint32_t, const VkSubmitInfo *, VkFence);
    VkResult (*QueueWaitIdle)(VkQueue);
    void     (*CmdPipelineBarrier)(VkCommandBuffer, VkFlags, VkFlags, VkFlags,
                                   uint32_t, const void *, uint32_t, const void *,
                                   uint32_t, const VkImageMemoryBarrier *);
    void     (*CmdCopyBufferToImage)(VkCommandBuffer, VkBuffer, VkImage, VkImageLayout, uint32_t, const VkBufferImageCopy *);
    void     (*CmdCopyImageToBuffer)(VkCommandBuffer, VkImage, VkImageLayout, VkBuffer, uint32_t, const VkBufferImageCopy *);
    void     (*CmdBeginRenderPass)(VkCommandBuffer, const VkRenderPassBeginInfo *, VkSubpassContents);
    void     (*CmdEndRenderPass)(VkCommandBuffer);
    void     (*CmdBindPipeline)(VkCommandBuffer, VkPipelineBindPoint, VkPipeline);
    void     (*CmdSetViewport)(VkCommandBuffer, uint32_t, uint32_t, const VkViewport *);
    void     (*CmdSetScissor)(VkCommandBuffer, uint32_t, uint32_t, const VkRect2D *);
    void     (*CmdBindVertexBuffers)(VkCommandBuffer, uint32_t, uint32_t, const VkBuffer *, const VkDeviceSize *);
    void     (*CmdBindIndexBuffer)(VkCommandBuffer, VkBuffer, VkDeviceSize, VkIndexType);
    void     (*CmdBindDescriptorSets)(VkCommandBuffer, VkPipelineBindPoint, VkPipelineLayout, uint32_t, uint32_t, const VkDescriptorSet *, uint32_t, const uint32_t *);
    void     (*CmdDrawIndexed)(VkCommandBuffer, uint32_t, uint32_t, uint32_t, int32_t, uint32_t);
} VkProcs;

struct AsterGpuTexture {
    VkImage             image;
    VkDeviceMemory      mem;
    VkImageView         view;
    uint32_t            w, h;
    AsterGpuPixelFormat fmt;
    bool                owned;
};

struct AsterGpuRenderTarget {
    AsterGpuTexture color;
    VkFramebuffer   fb_clear;
    VkFramebuffer   fb_load;
};

enum { VK_STAGING_CAP = 4u * 1024u * 1024u };

typedef struct {
    void                            *lib;
    VkProcs                          vk;
    VkInstance                       instance;
    VkPhysicalDevice                 phys;
    VkPhysicalDeviceMemoryProperties mem_props;
    VkDevice                         device;
    VkQueue                          queue;
    uint32_t                         queue_family;
    bool                             own_instance;
    bool                             own_device;

    VkCommandPool                    cmd_pool;
    VkCommandBuffer                  cmd_buf;
    VkCommandBuffer                  util_cmd;
    VkFence                          fence;
    VkDescriptorPool                 desc_pool;
    VkDescriptorSetLayout            desc_layout;
    VkPipelineLayout                 pipe_layout;
    VkRenderPass                     rp_clear;
    VkRenderPass                     rp_load;
    VkSampler                        smp_linear;
    VkSampler                        smp_nearest;
    VkShaderModule                   vs_mod;
    VkShaderModule                   fs_mods[ASTER_GPU_SHADER_COUNT];
    VkPipeline                       pipelines[ASTER_GPU_SHADER_COUNT][ASTER_GPU_BLEND_COUNT];

    /* Host-visible per-frame ring buffer for vertices, indices & uniforms */
    VkBuffer                         ring_buf;
    VkDeviceMemory                   ring_mem;
    uint8_t                         *ring_ptr;
    size_t                           ring_off;

    AsterGpuTexture                 *dummy_tex;
    AsterGpuRenderTarget            *active_rt;
    uint32_t                         max_tex_size;
    char                             renderer_name[256];
} VkGpuCtx;

static VkFormat map_vk_fmt(AsterGpuPixelFormat fmt)
{
    switch (fmt) {
    case ASTER_GPU_FMT_BGRA8_PREMUL: return VK_FORMAT_B8G8R8A8_UNORM;
    case ASTER_GPU_FMT_RGBA8_PREMUL: return VK_FORMAT_R8G8B8A8_UNORM;
    case ASTER_GPU_FMT_R8:           return VK_FORMAT_R8_UNORM;
    case ASTER_GPU_FMT_RG8:          return VK_FORMAT_R8G8_UNORM;
    default:                         return VK_FORMAT_B8G8R8A8_UNORM;
    }
}

static uint32_t find_mem_type(const VkPhysicalDeviceMemoryProperties *mp, uint32_t type_bits, VkFlags props)
{
    for (uint32_t i = 0u; i < mp->memoryTypeCount; ++i) {
        if ((type_bits & (1u << i)) && (mp->memoryTypes[i].propertyFlags & props) == props) {
            return i;
        }
    }
    return UINT32_MAX;
}

static bool vk_create_buffer(VkGpuCtx *v, VkDeviceSize sz, VkFlags usage, VkFlags mem_flags,
                             VkBuffer *out_buf, VkDeviceMemory *out_mem)
{
    VkBufferCreateInfo bci;
    memset(&bci, 0, sizeof(bci));
    bci.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
    bci.size = sz;
    bci.usage = usage;
    bci.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    if (v->vk.CreateBuffer(v->device, &bci, NULL, out_buf) != VK_SUCCESS) return false;

    VkMemoryRequirements mr;
    v->vk.GetBufferMemoryRequirements(v->device, *out_buf, &mr);
    uint32_t mt = find_mem_type(&v->mem_props, mr.memoryTypeBits, mem_flags);
    if (mt == UINT32_MAX) {
        v->vk.DestroyBuffer(v->device, *out_buf, NULL);
        *out_buf = VK_NULL_HANDLE;
        return false;
    }
    VkMemoryAllocateInfo mai;
    memset(&mai, 0, sizeof(mai));
    mai.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    mai.allocationSize = mr.size;
    mai.memoryTypeIndex = mt;
    if (v->vk.AllocateMemory(v->device, &mai, NULL, out_mem) != VK_SUCCESS) {
        v->vk.DestroyBuffer(v->device, *out_buf, NULL);
        *out_buf = VK_NULL_HANDLE;
        return false;
    }
    if (v->vk.BindBufferMemory(v->device, *out_buf, *out_mem, 0u) != VK_SUCCESS) {
        v->vk.FreeMemory(v->device, *out_mem, NULL);
        v->vk.DestroyBuffer(v->device, *out_buf, NULL);
        *out_buf = VK_NULL_HANDLE; *out_mem = VK_NULL_HANDLE;
        return false;
    }
    return true;
}

static void vk_transition_image(VkGpuCtx *v, VkCommandBuffer cb, VkImage img,
                                VkImageLayout old_l, VkImageLayout new_l,
                                VkFlags src_acc, VkFlags dst_acc,
                                VkFlags src_stg, VkFlags dst_stg)
{
    VkImageMemoryBarrier b;
    memset(&b, 0, sizeof(b));
    b.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
    b.srcAccessMask = src_acc; b.dstAccessMask = dst_acc;
    b.oldLayout = old_l; b.newLayout = new_l;
    b.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    b.image = img;
    b.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    b.subresourceRange.levelCount = 1u;
    b.subresourceRange.layerCount = 1u;
    v->vk.CmdPipelineBarrier(cb, src_stg, dst_stg, 0u, 0u, NULL, 0u, NULL, 1u, &b);
}

static VkPipeline vk_get_pipeline(VkGpuCtx *v, AsterGpuShaderKind sh, AsterGpuBlendOp bl)
{
    if (sh >= ASTER_GPU_SHADER_COUNT || bl >= ASTER_GPU_BLEND_COUNT) return VK_NULL_HANDLE;
    if (v->pipelines[sh][bl]) return v->pipelines[sh][bl];

    VkPipelineShaderStageCreateInfo stages[2];
    memset(stages, 0, sizeof(stages));
    stages[0].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    stages[0].stage = VK_SHADER_STAGE_VERTEX_BIT;
    stages[0].module = v->vs_mod;
    stages[0].pName = "main";
    stages[1].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    stages[1].stage = VK_SHADER_STAGE_FRAGMENT_BIT;
    stages[1].module = v->fs_mods[sh];
    stages[1].pName = "main";

    VkVertexInputBindingDescription vbind = { 0u, (uint32_t)sizeof(AsterGpuVertex), VK_VERTEX_INPUT_RATE_VERTEX };
    VkVertexInputAttributeDescription vattrs[3] = {
        { 0u, 0u, VK_FORMAT_R32G32_SFLOAT,  (uint32_t)offsetof(AsterGpuVertex, x) },
        { 1u, 0u, VK_FORMAT_R32G32_SFLOAT,  (uint32_t)offsetof(AsterGpuVertex, u) },
        { 2u, 0u, VK_FORMAT_B8G8R8A8_UNORM, (uint32_t)offsetof(AsterGpuVertex, color) }
    };
    VkPipelineVertexInputStateCreateInfo vi;
    memset(&vi, 0, sizeof(vi));
    vi.sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO;
    vi.vertexBindingDescriptionCount = 1u; vi.pVertexBindingDescriptions = &vbind;
    vi.vertexAttributeDescriptionCount = 3u; vi.pVertexAttributeDescriptions = vattrs;

    VkPipelineInputAssemblyStateCreateInfo ia;
    memset(&ia, 0, sizeof(ia));
    ia.sType = VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO;
    ia.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;

    VkPipelineViewportStateCreateInfo vp;
    memset(&vp, 0, sizeof(vp));
    vp.sType = VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO;
    vp.viewportCount = 1u; vp.scissorCount = 1u;

    VkPipelineRasterizationStateCreateInfo rs;
    memset(&rs, 0, sizeof(rs));
    rs.sType = VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO;
    rs.polygonMode = VK_POLYGON_MODE_FILL;
    rs.cullMode = VK_CULL_MODE_NONE;
    rs.frontFace = VK_FRONT_FACE_COUNTER_CLOCKWISE;
    rs.lineWidth = 1.0f;

    VkPipelineMultisampleStateCreateInfo ms;
    memset(&ms, 0, sizeof(ms));
    ms.sType = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO;
    ms.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;

    VkPipelineColorBlendAttachmentState ba;
    memset(&ba, 0, sizeof(ba));
    ba.colorWriteMask = VK_COLOR_COMPONENT_ALL_BITS;
    ba.blendEnable = (bl != ASTER_GPU_BLEND_SRC) ? VK_TRUE : VK_FALSE;
    ba.colorBlendOp = VK_BLEND_OP_ADD;
    ba.alphaBlendOp = VK_BLEND_OP_ADD;
    switch (bl) {
    case ASTER_GPU_BLEND_DEST_OUT:
        ba.srcColorBlendFactor = VK_BLEND_FACTOR_ZERO; ba.dstColorBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
        ba.srcAlphaBlendFactor = VK_BLEND_FACTOR_ZERO; ba.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
        break;
    case ASTER_GPU_BLEND_DEST_IN:
        ba.srcColorBlendFactor = VK_BLEND_FACTOR_ZERO; ba.dstColorBlendFactor = VK_BLEND_FACTOR_SRC_ALPHA;
        ba.srcAlphaBlendFactor = VK_BLEND_FACTOR_ZERO; ba.dstAlphaBlendFactor = VK_BLEND_FACTOR_SRC_ALPHA;
        break;
    case ASTER_GPU_BLEND_PLUS_LIGHTER:
        ba.srcColorBlendFactor = VK_BLEND_FACTOR_ONE; ba.dstColorBlendFactor = VK_BLEND_FACTOR_ONE;
        ba.srcAlphaBlendFactor = VK_BLEND_FACTOR_ONE; ba.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
        break;
    case ASTER_GPU_BLEND_MULTIPLY:
        ba.srcColorBlendFactor = VK_BLEND_FACTOR_DST_COLOR; ba.dstColorBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
        ba.srcAlphaBlendFactor = VK_BLEND_FACTOR_ONE; ba.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
        break;
    case ASTER_GPU_BLEND_SCREEN:
        ba.srcColorBlendFactor = VK_BLEND_FACTOR_ONE; ba.dstColorBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_COLOR;
        ba.srcAlphaBlendFactor = VK_BLEND_FACTOR_ONE; ba.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
        break;
    default:
        ba.srcColorBlendFactor = VK_BLEND_FACTOR_ONE; ba.dstColorBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
        ba.srcAlphaBlendFactor = VK_BLEND_FACTOR_ONE; ba.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
        break;
    }

    VkPipelineColorBlendStateCreateInfo cb;
    memset(&cb, 0, sizeof(cb));
    cb.sType = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO;
    cb.attachmentCount = 1u; cb.pAttachments = &ba;

    VkDynamicState dstates[2] = { VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR };
    VkPipelineDynamicStateCreateInfo ds;
    memset(&ds, 0, sizeof(ds));
    ds.sType = VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO;
    ds.dynamicStateCount = 2u; ds.pDynamicStates = dstates;

    VkGraphicsPipelineCreateInfo pci;
    memset(&pci, 0, sizeof(pci));
    pci.sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO;
    pci.stageCount = 2u; pci.pStages = stages;
    pci.pVertexInputState = &vi; pci.pInputAssemblyState = &ia;
    pci.pViewportState = &vp; pci.pRasterizationState = &rs;
    pci.pMultisampleState = &ms; pci.pColorBlendState = &cb;
    pci.pDynamicState = &ds; pci.layout = v->pipe_layout;
    pci.renderPass = v->rp_clear;

    VkPipeline pipe = VK_NULL_HANDLE;
    if (v->vk.CreateGraphicsPipelines(v->device, VK_NULL_HANDLE, 1u, &pci, NULL, &pipe) == VK_SUCCESS) {
        v->pipelines[sh][bl] = pipe;
    }
    return pipe;
}

static AsterStatus vk_get_caps(void *ctx, AsterGpuCaps *out_caps)
{
    VkGpuCtx *v = (VkGpuCtx *)ctx;
    if (!v || !out_caps) return ASTER_INVALID;
    memset(out_caps, 0, sizeof(*out_caps));
    out_caps->abi_version = ASTER_GPU_ABI_VERSION;
    out_caps->struct_size = sizeof(*out_caps);
    out_caps->kind = ASTER_GPU_VULKAN;
    out_caps->backend_name = "vulkan";
    out_caps->renderer_name = v->renderer_name;
    out_caps->max_texture_size = v->max_tex_size ? v->max_tex_size : 4096u;
    out_caps->caps_flags = ASTER_GPU_CAP_EXTERNAL_TEXTURE | ASTER_GPU_CAP_YUV_VIDEO;
    return ASTER_OK;
}

static void vk_destroy_tex(void *ctx, AsterGpuTexture *tex)
{
    VkGpuCtx *v = (VkGpuCtx *)ctx;
    if (!v || !tex) return;
    if (tex->view) v->vk.DestroyImageView(v->device, tex->view, NULL);
    if (tex->owned && tex->image) v->vk.DestroyImage(v->device, tex->image, NULL);
    if (tex->owned && tex->mem) v->vk.FreeMemory(v->device, tex->mem, NULL);
    free(tex);
}

static void vk_destroy(void *ctx)
{
    VkGpuCtx *v = (VkGpuCtx *)ctx;
    if (!v) return;
    if (v->device) {
        if (v->vk.DeviceWaitIdle) (void)v->vk.DeviceWaitIdle(v->device);
        if (v->dummy_tex) vk_destroy_tex(v, v->dummy_tex);
        for (int s = 0; s < ASTER_GPU_SHADER_COUNT; ++s) {
            for (int b = 0; b < ASTER_GPU_BLEND_COUNT; ++b) {
                if (v->pipelines[s][b]) v->vk.DestroyPipeline(v->device, v->pipelines[s][b], NULL);
            }
            if (v->fs_mods[s]) v->vk.DestroyShaderModule(v->device, v->fs_mods[s], NULL);
        }
        if (v->vs_mod) v->vk.DestroyShaderModule(v->device, v->vs_mod, NULL);
        if (v->ring_ptr && v->ring_mem) v->vk.UnmapMemory(v->device, v->ring_mem);
        if (v->ring_buf) v->vk.DestroyBuffer(v->device, v->ring_buf, NULL);
        if (v->ring_mem) v->vk.FreeMemory(v->device, v->ring_mem, NULL);
        if (v->smp_linear) v->vk.DestroySampler(v->device, v->smp_linear, NULL);
        if (v->smp_nearest) v->vk.DestroySampler(v->device, v->smp_nearest, NULL);
        if (v->rp_clear) v->vk.DestroyRenderPass(v->device, v->rp_clear, NULL);
        if (v->rp_load) v->vk.DestroyRenderPass(v->device, v->rp_load, NULL);
        if (v->pipe_layout) v->vk.DestroyPipelineLayout(v->device, v->pipe_layout, NULL);
        if (v->desc_layout) v->vk.DestroyDescriptorSetLayout(v->device, v->desc_layout, NULL);
        if (v->desc_pool) v->vk.DestroyDescriptorPool(v->device, v->desc_pool, NULL);
        if (v->fence) v->vk.DestroyFence(v->device, v->fence, NULL);
        if (v->cmd_pool) v->vk.DestroyCommandPool(v->device, v->cmd_pool, NULL);
        if (v->own_device) v->vk.DestroyDevice(v->device, NULL);
    }
    if (v->own_instance && v->instance && v->vk.DestroyInstance) {
        v->vk.DestroyInstance(v->instance, NULL);
    }
    if (v->lib) dlclose(v->lib);
    free(v);
}

static AsterStatus vk_upload_region(VkGpuCtx *v, AsterGpuTexture *t,
                                    uint32_t x, uint32_t y, uint32_t w, uint32_t h,
                                    const void *pixels, uint32_t stride_bytes, bool initial)
{
    uint32_t bpp = (t->fmt == ASTER_GPU_FMT_R8) ? 1u : ((t->fmt == ASTER_GPU_FMT_RG8) ? 2u : 4u);
    uint32_t row_bytes = w * bpp;
    uint32_t src_stride = stride_bytes ? stride_bytes : row_bytes;
    VkDeviceSize bytes = (VkDeviceSize)row_bytes * h;

    VkBuffer stg_buf = VK_NULL_HANDLE;
    VkDeviceMemory stg_mem = VK_NULL_HANDLE;
    if (!vk_create_buffer(v, bytes, VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
                          VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
                          &stg_buf, &stg_mem)) {
        return ASTER_NOMEM;
    }
    void *mapped = NULL;
    if (v->vk.MapMemory(v->device, stg_mem, 0u, bytes, 0u, &mapped) != VK_SUCCESS) {
        v->vk.DestroyBuffer(v->device, stg_buf, NULL);
        v->vk.FreeMemory(v->device, stg_mem, NULL);
        return ASTER_IO;
    }
    if (src_stride == row_bytes) {
        memcpy(mapped, pixels, (size_t)bytes);
    } else {
        for (uint32_t row = 0u; row < h; ++row) {
            memcpy((uint8_t *)mapped + (size_t)row * row_bytes,
                   (const uint8_t *)pixels + (size_t)row * src_stride, row_bytes);
        }
    }
    v->vk.UnmapMemory(v->device, stg_mem);

    VkCommandBufferBeginInfo bi = { VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO, NULL, VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT, NULL };
    (void)v->vk.ResetCommandBuffer(v->util_cmd, 0u);
    (void)v->vk.BeginCommandBuffer(v->util_cmd, &bi);
    vk_transition_image(v, v->util_cmd, t->image,
                        initial ? VK_IMAGE_LAYOUT_UNDEFINED : VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                        VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                        initial ? 0u : VK_ACCESS_SHADER_READ_BIT, VK_ACCESS_TRANSFER_WRITE_BIT,
                        initial ? VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT : VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
                        VK_PIPELINE_STAGE_TRANSFER_BIT);
    VkBufferImageCopy cp;
    memset(&cp, 0, sizeof(cp));
    cp.imageSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    cp.imageSubresource.layerCount = 1u;
    cp.imageOffset = (VkOffset3D){ (int32_t)x, (int32_t)y, 0 };
    cp.imageExtent = (VkExtent3D){ w, h, 1u };
    v->vk.CmdCopyBufferToImage(v->util_cmd, stg_buf, t->image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1u, &cp);
    vk_transition_image(v, v->util_cmd, t->image,
                        VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                        VK_ACCESS_TRANSFER_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT,
                        VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT);
    (void)v->vk.EndCommandBuffer(v->util_cmd);

    VkSubmitInfo si;
    memset(&si, 0, sizeof(si));
    si.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
    si.commandBufferCount = 1u; si.pCommandBuffers = &v->util_cmd;
    (void)v->vk.QueueSubmit(v->queue, 1u, &si, VK_NULL_HANDLE);
    (void)v->vk.QueueWaitIdle(v->queue);

    v->vk.DestroyBuffer(v->device, stg_buf, NULL);
    v->vk.FreeMemory(v->device, stg_mem, NULL);
    return ASTER_OK;
}

static AsterStatus vk_create_tex(void *ctx, uint32_t w, uint32_t h, AsterGpuPixelFormat fmt,
                                 const void *initial_pixels, uint32_t stride_bytes,
                                 AsterGpuTexture **out_tex)
{
    VkGpuCtx *v = (VkGpuCtx *)ctx;
    if (!v || !w || !h || !out_tex) return ASTER_INVALID;
    *out_tex = NULL;

    AsterGpuTexture *t = (AsterGpuTexture *)calloc(1u, sizeof(*t));
    if (!t) return ASTER_NOMEM;
    t->w = w; t->h = h; t->fmt = fmt; t->owned = true;

    VkImageCreateInfo ici;
    memset(&ici, 0, sizeof(ici));
    ici.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
    ici.imageType = VK_IMAGE_TYPE_2D;
    ici.format = map_vk_fmt(fmt);
    ici.extent = (VkExtent3D){ w, h, 1u };
    ici.mipLevels = 1u; ici.arrayLayers = 1u;
    ici.samples = VK_SAMPLE_COUNT_1_BIT;
    ici.tiling = VK_IMAGE_TILING_OPTIMAL;
    ici.usage = VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
    ici.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    ici.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    if (v->vk.CreateImage(v->device, &ici, NULL, &t->image) != VK_SUCCESS) { free(t); return ASTER_IO; }

    VkMemoryRequirements mr;
    v->vk.GetImageMemoryRequirements(v->device, t->image, &mr);
    uint32_t mt = find_mem_type(&v->mem_props, mr.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
    if (mt == UINT32_MAX) mt = find_mem_type(&v->mem_props, mr.memoryTypeBits, 0u);
    VkMemoryAllocateInfo mai = { VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, NULL, mr.size, mt };
    if (mt == UINT32_MAX || v->vk.AllocateMemory(v->device, &mai, NULL, &t->mem) != VK_SUCCESS ||
        v->vk.BindImageMemory(v->device, t->image, t->mem, 0u) != VK_SUCCESS) {
        vk_destroy_tex(v, t);
        return ASTER_NOMEM;
    }

    VkImageViewCreateInfo ivci;
    memset(&ivci, 0, sizeof(ivci));
    ivci.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
    ivci.image = t->image; ivci.viewType = VK_IMAGE_VIEW_TYPE_2D; ivci.format = ici.format;
    ivci.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    ivci.subresourceRange.levelCount = 1u; ivci.subresourceRange.layerCount = 1u;
    if (v->vk.CreateImageView(v->device, &ivci, NULL, &t->view) != VK_SUCCESS) {
        vk_destroy_tex(v, t);
        return ASTER_IO;
    }

    if (initial_pixels) {
        AsterStatus st = vk_upload_region(v, t, 0u, 0u, w, h, initial_pixels, stride_bytes, true);
        if (st != ASTER_OK) { vk_destroy_tex(v, t); return st; }
    }
    *out_tex = t;
    return ASTER_OK;
}

static AsterStatus vk_update_tex(void *ctx, AsterGpuTexture *tex,
                                 uint32_t x, uint32_t y, uint32_t w, uint32_t h,
                                 const void *pixels, uint32_t stride_bytes)
{
    VkGpuCtx *v = (VkGpuCtx *)ctx;
    if (!v || !tex || !pixels || !w || !h) return ASTER_INVALID;
    return vk_upload_region(v, tex, x, y, w, h, pixels, stride_bytes, false);
}

static AsterStatus vk_import_ext_tex(void *ctx, const AsterGpuExternalTextureDesc *desc,
                                     AsterGpuTexture **out_tex)
{
    VkGpuCtx *v = (VkGpuCtx *)ctx;
    if (!v || !desc || !desc->width || !desc->height || !out_tex) return ASTER_INVALID;
    *out_tex = NULL;

    AsterGpuTexture *t = (AsterGpuTexture *)calloc(1u, sizeof(*t));
    if (!t) return ASTER_NOMEM;
    t->w = desc->width; t->h = desc->height; t->fmt = desc->format;
    VkFormat vfmt = map_vk_fmt(desc->format);

    if (desc->kind == ASTER_GPU_EXT_VK_IMAGE) {
        t->image = (VkImage)(uintptr_t)desc->handle;
        t->owned = false;
    } else if (desc->kind == ASTER_GPU_EXT_DMABUF_FD) {
        VkImageCreateInfo ici;
        memset(&ici, 0, sizeof(ici));
        ici.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
        ici.imageType = VK_IMAGE_TYPE_2D; ici.format = vfmt;
        ici.extent = (VkExtent3D){ desc->width, desc->height, 1u };
        ici.mipLevels = 1u; ici.arrayLayers = 1u;
        ici.samples = VK_SAMPLE_COUNT_1_BIT; ici.tiling = VK_IMAGE_TILING_LINEAR;
        ici.usage = VK_IMAGE_USAGE_SAMPLED_BIT; ici.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
        if (v->vk.CreateImage(v->device, &ici, NULL, &t->image) != VK_SUCCESS) { free(t); return ASTER_IO; }
        VkMemoryRequirements mr;
        v->vk.GetImageMemoryRequirements(v->device, t->image, &mr);
        uint32_t mt = find_mem_type(&v->mem_props, mr.memoryTypeBits, 0u);
        VkImportMemoryFdInfoKHR imp = {
            VK_STRUCTURE_TYPE_IMPORT_MEMORY_FD_INFO_KHR, NULL,
            VK_EXTERNAL_MEMORY_HANDLE_TYPE_DMA_BUF_BIT_EXT, (int)(intptr_t)desc->handle
        };
        VkMemoryAllocateInfo mai = { VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, &imp, mr.size, mt };
        t->owned = true;
        if (mt == UINT32_MAX || v->vk.AllocateMemory(v->device, &mai, NULL, &t->mem) != VK_SUCCESS ||
            v->vk.BindImageMemory(v->device, t->image, t->mem, 0u) != VK_SUCCESS) {
            vk_destroy_tex(v, t);
            return ASTER_UNSUPPORTED;
        }
    } else {
        free(t);
        return ASTER_UNSUPPORTED;
    }

    VkImageViewCreateInfo ivci;
    memset(&ivci, 0, sizeof(ivci));
    ivci.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
    ivci.image = t->image; ivci.viewType = VK_IMAGE_VIEW_TYPE_2D; ivci.format = vfmt;
    ivci.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    ivci.subresourceRange.levelCount = 1u; ivci.subresourceRange.layerCount = 1u;
    if (v->vk.CreateImageView(v->device, &ivci, NULL, &t->view) != VK_SUCCESS) {
        vk_destroy_tex(v, t);
        return ASTER_IO;
    }
    *out_tex = t;
    return ASTER_OK;
}

static void vk_destroy_rt(void *ctx, AsterGpuRenderTarget *rt)
{
    VkGpuCtx *v = (VkGpuCtx *)ctx;
    if (!v || !rt) return;
    if (rt->fb_clear) v->vk.DestroyFramebuffer(v->device, rt->fb_clear, NULL);
    if (rt->fb_load) v->vk.DestroyFramebuffer(v->device, rt->fb_load, NULL);
    if (rt->color.view) v->vk.DestroyImageView(v->device, rt->color.view, NULL);
    if (rt->color.image) v->vk.DestroyImage(v->device, rt->color.image, NULL);
    if (rt->color.mem) v->vk.FreeMemory(v->device, rt->color.mem, NULL);
    free(rt);
}

static AsterStatus vk_create_rt(void *ctx, uint32_t w, uint32_t h,
                                AsterGpuRenderTarget **out_rt, AsterGpuTexture **out_color_tex)
{
    VkGpuCtx *v = (VkGpuCtx *)ctx;
    if (!v || !w || !h || !out_rt) return ASTER_INVALID;
    *out_rt = NULL;
    if (out_color_tex) *out_color_tex = NULL;

    AsterGpuRenderTarget *rt = (AsterGpuRenderTarget *)calloc(1u, sizeof(*rt));
    if (!rt) return ASTER_NOMEM;
    rt->color.w = w; rt->color.h = h;
    rt->color.fmt = ASTER_GPU_FMT_BGRA8_PREMUL;
    rt->color.owned = true;

    VkImageCreateInfo ici;
    memset(&ici, 0, sizeof(ici));
    ici.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
    ici.imageType = VK_IMAGE_TYPE_2D;
    ici.format = VK_FORMAT_B8G8R8A8_UNORM;
    ici.extent = (VkExtent3D){ w, h, 1u };
    ici.mipLevels = 1u; ici.arrayLayers = 1u;
    ici.samples = VK_SAMPLE_COUNT_1_BIT;
    ici.tiling = VK_IMAGE_TILING_OPTIMAL;
    ici.usage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
    ici.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    if (v->vk.CreateImage(v->device, &ici, NULL, &rt->color.image) != VK_SUCCESS) { free(rt); return ASTER_IO; }

    VkMemoryRequirements mr;
    v->vk.GetImageMemoryRequirements(v->device, rt->color.image, &mr);
    uint32_t mt = find_mem_type(&v->mem_props, mr.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
    if (mt == UINT32_MAX) mt = find_mem_type(&v->mem_props, mr.memoryTypeBits, 0u);
    VkMemoryAllocateInfo mai = { VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, NULL, mr.size, mt };
    if (mt == UINT32_MAX || v->vk.AllocateMemory(v->device, &mai, NULL, &rt->color.mem) != VK_SUCCESS ||
        v->vk.BindImageMemory(v->device, rt->color.image, rt->color.mem, 0u) != VK_SUCCESS) {
        vk_destroy_rt(v, rt);
        return ASTER_NOMEM;
    }

    VkImageViewCreateInfo ivci;
    memset(&ivci, 0, sizeof(ivci));
    ivci.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
    ivci.image = rt->color.image; ivci.viewType = VK_IMAGE_VIEW_TYPE_2D;
    ivci.format = VK_FORMAT_B8G8R8A8_UNORM;
    ivci.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    ivci.subresourceRange.levelCount = 1u; ivci.subresourceRange.layerCount = 1u;
    if (v->vk.CreateImageView(v->device, &ivci, NULL, &rt->color.view) != VK_SUCCESS) {
        vk_destroy_rt(v, rt);
        return ASTER_IO;
    }

    VkFramebufferCreateInfo fci;
    memset(&fci, 0, sizeof(fci));
    fci.sType = VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO;
    fci.attachmentCount = 1u; fci.pAttachments = &rt->color.view;
    fci.width = w; fci.height = h; fci.layers = 1u;
    fci.renderPass = v->rp_clear;
    if (v->vk.CreateFramebuffer(v->device, &fci, NULL, &rt->fb_clear) != VK_SUCCESS) {
        vk_destroy_rt(v, rt); return ASTER_IO;
    }
    fci.renderPass = v->rp_load;
    if (v->vk.CreateFramebuffer(v->device, &fci, NULL, &rt->fb_load) != VK_SUCCESS) {
        vk_destroy_rt(v, rt); return ASTER_IO;
    }

    *out_rt = rt;
    if (out_color_tex) *out_color_tex = &rt->color;
    return ASTER_OK;
}

static AsterStatus vk_begin_frame(void *ctx)
{
    VkGpuCtx *v = (VkGpuCtx *)ctx;
    if (!v) return ASTER_INVALID;
    v->ring_off = 0u;
    (void)v->vk.ResetDescriptorPool(v->device, v->desc_pool, 0u);
    (void)v->vk.ResetCommandBuffer(v->cmd_buf, 0u);
    VkCommandBufferBeginInfo bi = { VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO, NULL, VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT, NULL };
    return v->vk.BeginCommandBuffer(v->cmd_buf, &bi) == VK_SUCCESS ? ASTER_OK : ASTER_IO;
}

static AsterStatus vk_begin_pass(void *ctx, AsterGpuRenderTarget *rt, const AsterGpuPassDesc *desc)
{
    VkGpuCtx *v = (VkGpuCtx *)ctx;
    if (!v || !rt || !desc) return ASTER_INVALID;
    v->active_rt = rt;

    VkClearValue cv;
    memset(&cv, 0, sizeof(cv));
    float a = (float)desc->clear_color.a / 255.0f;
    cv.color.float32[0] = ((float)desc->clear_color.r / 255.0f) * a;
    cv.color.float32[1] = ((float)desc->clear_color.g / 255.0f) * a;
    cv.color.float32[2] = ((float)desc->clear_color.b / 255.0f) * a;
    cv.color.float32[3] = a;

    VkRenderPassBeginInfo rbi;
    memset(&rbi, 0, sizeof(rbi));
    rbi.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO;
    rbi.renderPass = desc->clear ? v->rp_clear : v->rp_load;
    rbi.framebuffer = desc->clear ? rt->fb_clear : rt->fb_load;
    rbi.renderArea.extent = (VkExtent2D){ rt->color.w, rt->color.h };
    rbi.clearValueCount = desc->clear ? 1u : 0u;
    rbi.pClearValues = desc->clear ? &cv : NULL;

    v->vk.CmdBeginRenderPass(v->cmd_buf, &rbi, VK_SUBPASS_CONTENTS_INLINE);
    VkViewport vp = { 0.0f, 0.0f, (float)rt->color.w, (float)rt->color.h, 0.0f, 1.0f };
    v->vk.CmdSetViewport(v->cmd_buf, 0u, 1u, &vp);
    VkRect2D sc = (desc->has_scissor && desc->scissor.width && desc->scissor.height)
        ? (VkRect2D){ { (int32_t)desc->scissor.x, (int32_t)desc->scissor.y }, { desc->scissor.width, desc->scissor.height } }
        : (VkRect2D){ { 0, 0 }, { rt->color.w, rt->color.h } };
    v->vk.CmdSetScissor(v->cmd_buf, 0u, 1u, &sc);
    return ASTER_OK;
}

static size_t ring_alloc(VkGpuCtx *v, size_t bytes, size_t align)
{
    size_t off = (v->ring_off + align - 1u) & ~(align - 1u);
    if (off + bytes > VK_STAGING_CAP) return SIZE_MAX;
    v->ring_off = off + bytes;
    return off;
}

static AsterStatus vk_draw_mesh(void *ctx, const AsterGpuDrawCmd *cmd)
{
    VkGpuCtx *v = (VkGpuCtx *)ctx;
    if (!v || !v->active_rt || !cmd || !cmd->vertices || !cmd->indices ||
        !cmd->vertex_count || !cmd->index_count || !cmd->uniforms) {
        return ASTER_INVALID;
    }

    VkPipeline pipe = vk_get_pipeline(v, cmd->shader, cmd->blend);
    if (!pipe) return ASTER_IO;

    size_t vbytes = (size_t)cmd->vertex_count * sizeof(AsterGpuVertex);
    size_t ibytes = (size_t)cmd->index_count * sizeof(uint16_t);
    size_t ubytes = sizeof(AsterGpuUniforms);
    size_t voff = ring_alloc(v, vbytes, 16u);
    size_t ioff = ring_alloc(v, ibytes, 4u);
    size_t uoff = ring_alloc(v, ubytes, 256u);
    if (voff == SIZE_MAX || ioff == SIZE_MAX || uoff == SIZE_MAX) return ASTER_NOMEM;

    memcpy(v->ring_ptr + voff, cmd->vertices, vbytes);
    memcpy(v->ring_ptr + ioff, cmd->indices, ibytes);
    memcpy(v->ring_ptr + uoff, cmd->uniforms, ubytes);

    VkDescriptorSet dset = VK_NULL_HANDLE;
    VkDescriptorSetAllocateInfo dsai = {
        VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO, NULL, v->desc_pool, 1u, &v->desc_layout
    };
    if (v->vk.AllocateDescriptorSets(v->device, &dsai, &dset) != VK_SUCCESS) return ASTER_NOMEM;

    VkDescriptorBufferInfo bi = { v->ring_buf, (VkDeviceSize)uoff, (VkDeviceSize)ubytes };
    VkSampler smp = (cmd->filter == ASTER_GPU_FILTER_NEAREST) ? v->smp_nearest : v->smp_linear;
    VkDescriptorImageInfo ii[3];
    for (int i = 0; i < 3; ++i) {
        AsterGpuTexture *tx = cmd->textures[i] ? cmd->textures[i] : v->dummy_tex;
        ii[i] = (VkDescriptorImageInfo){ smp, tx ? tx->view : VK_NULL_HANDLE, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
    }
    VkWriteDescriptorSet writes[4];
    memset(writes, 0, sizeof(writes));
    writes[0].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    writes[0].dstSet = dset; writes[0].dstBinding = 0u; writes[0].descriptorCount = 1u;
    writes[0].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER; writes[0].pBufferInfo = &bi;
    for (int i = 0; i < 3; ++i) {
        writes[1 + i].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        writes[1 + i].dstSet = dset; writes[1 + i].dstBinding = (uint32_t)(1 + i);
        writes[1 + i].descriptorCount = 1u;
        writes[1 + i].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        writes[1 + i].pImageInfo = &ii[i];
    }
    v->vk.UpdateDescriptorSets(v->device, 4u, writes, 0u, NULL);

    VkRect2D sc = (cmd->has_scissor && cmd->scissor.width && cmd->scissor.height)
        ? (VkRect2D){ { (int32_t)cmd->scissor.x, (int32_t)cmd->scissor.y }, { cmd->scissor.width, cmd->scissor.height } }
        : (VkRect2D){ { 0, 0 }, { v->active_rt->color.w, v->active_rt->color.h } };
    v->vk.CmdSetScissor(v->cmd_buf, 0u, 1u, &sc);
    v->vk.CmdBindPipeline(v->cmd_buf, VK_PIPELINE_BIND_POINT_GRAPHICS, pipe);
    v->vk.CmdBindDescriptorSets(v->cmd_buf, VK_PIPELINE_BIND_POINT_GRAPHICS, v->pipe_layout, 0u, 1u, &dset, 0u, NULL);
    VkDeviceSize vb_off = (VkDeviceSize)voff;
    v->vk.CmdBindVertexBuffers(v->cmd_buf, 0u, 1u, &v->ring_buf, &vb_off);
    v->vk.CmdBindIndexBuffer(v->cmd_buf, v->ring_buf, (VkDeviceSize)ioff, VK_INDEX_TYPE_UINT16);
    v->vk.CmdDrawIndexed(v->cmd_buf, cmd->index_count, 1u, 0u, 0, 0u);
    return ASTER_OK;
}

static AsterStatus vk_end_pass(void *ctx)
{
    VkGpuCtx *v = (VkGpuCtx *)ctx;
    if (!v) return ASTER_INVALID;
    v->vk.CmdEndRenderPass(v->cmd_buf);
    v->active_rt = NULL;
    return ASTER_OK;
}

static AsterStatus vk_end_frame(void *ctx)
{
    VkGpuCtx *v = (VkGpuCtx *)ctx;
    if (!v) return ASTER_INVALID;
    if (v->vk.EndCommandBuffer(v->cmd_buf) != VK_SUCCESS) return ASTER_IO;
    (void)v->vk.ResetFences(v->device, 1u, &v->fence);
    VkSubmitInfo si;
    memset(&si, 0, sizeof(si));
    si.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
    si.commandBufferCount = 1u; si.pCommandBuffers = &v->cmd_buf;
    if (v->vk.QueueSubmit(v->queue, 1u, &si, v->fence) != VK_SUCCESS) return ASTER_IO;
    (void)v->vk.WaitForFences(v->device, 1u, &v->fence, VK_TRUE, UINT64_MAX);
    return ASTER_OK;
}

static AsterStatus vk_readback(void *ctx, AsterGpuRenderTarget *rt,
                               AsterPixelRect rect, uint32_t *dst_pixels, uint32_t dst_stride_pixels)
{
    VkGpuCtx *v = (VkGpuCtx *)ctx;
    if (!v || !rt || !dst_pixels || !rect.width || !rect.height) return ASTER_INVALID;
    VkDeviceSize bytes = (VkDeviceSize)rect.width * rect.height * 4u;

    VkBuffer stg_buf = VK_NULL_HANDLE;
    VkDeviceMemory stg_mem = VK_NULL_HANDLE;
    if (!vk_create_buffer(v, bytes, VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                          VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
                          &stg_buf, &stg_mem)) {
        return ASTER_NOMEM;
    }

    VkCommandBufferBeginInfo bi = { VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO, NULL, VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT, NULL };
    (void)v->vk.ResetCommandBuffer(v->util_cmd, 0u);
    (void)v->vk.BeginCommandBuffer(v->util_cmd, &bi);
    vk_transition_image(v, v->util_cmd, rt->color.image,
                        VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                        VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT, VK_ACCESS_TRANSFER_READ_BIT,
                        VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT);
    VkBufferImageCopy cp;
    memset(&cp, 0, sizeof(cp));
    cp.imageSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    cp.imageSubresource.layerCount = 1u;
    cp.imageOffset = (VkOffset3D){ (int32_t)rect.x, (int32_t)rect.y, 0 };
    cp.imageExtent = (VkExtent3D){ rect.width, rect.height, 1u };
    v->vk.CmdCopyImageToBuffer(v->util_cmd, rt->color.image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, stg_buf, 1u, &cp);
    vk_transition_image(v, v->util_cmd, rt->color.image,
                        VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                        VK_ACCESS_TRANSFER_READ_BIT, VK_ACCESS_SHADER_READ_BIT,
                        VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT);
    (void)v->vk.EndCommandBuffer(v->util_cmd);

    VkSubmitInfo si;
    memset(&si, 0, sizeof(si));
    si.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
    si.commandBufferCount = 1u; si.pCommandBuffers = &v->util_cmd;
    (void)v->vk.QueueSubmit(v->queue, 1u, &si, VK_NULL_HANDLE);
    (void)v->vk.QueueWaitIdle(v->queue);

    void *mapped = NULL;
    if (v->vk.MapMemory(v->device, stg_mem, 0u, bytes, 0u, &mapped) == VK_SUCCESS) {
        for (uint32_t row = 0u; row < rect.height; ++row) {
            memcpy(dst_pixels + (size_t)row * dst_stride_pixels,
                   (const uint8_t *)mapped + (size_t)row * rect.width * 4u,
                   (size_t)rect.width * 4u);
        }
        v->vk.UnmapMemory(v->device, stg_mem);
    }

    v->vk.DestroyBuffer(v->device, stg_buf, NULL);
    v->vk.FreeMemory(v->device, stg_mem, NULL);
    return ASTER_OK;
}

static bool load_vk_instance_procs(VkGpuCtx *v)
{
#define IL(fn) do { \
    PFN_vkVoidFunction f = v->vk.GetInstanceProcAddr(v->instance, "vk" #fn); \
    if (!f) return false; \
    memcpy(&v->vk.fn, &f, sizeof(f)); \
} while (0)
    IL(DestroyInstance); IL(EnumeratePhysicalDevices);
    IL(GetPhysicalDeviceProperties); IL(GetPhysicalDeviceQueueFamilyProperties);
    IL(GetPhysicalDeviceMemoryProperties); IL(CreateDevice); IL(GetDeviceProcAddr);
#undef IL
    return true;
}

static bool load_vk_device_procs(VkGpuCtx *v)
{
#define DL(fn) do { \
    PFN_vkVoidFunction f = v->vk.GetDeviceProcAddr(v->device, "vk" #fn); \
    if (!f) return false; \
    memcpy(&v->vk.fn, &f, sizeof(f)); \
} while (0)
    DL(DestroyDevice); DL(GetDeviceQueue); DL(DeviceWaitIdle);
    DL(AllocateMemory); DL(FreeMemory); DL(MapMemory); DL(UnmapMemory);
    DL(CreateBuffer); DL(DestroyBuffer); DL(GetBufferMemoryRequirements); DL(BindBufferMemory);
    DL(CreateImage); DL(DestroyImage); DL(GetImageMemoryRequirements); DL(BindImageMemory);
    DL(CreateImageView); DL(DestroyImageView); DL(CreateSampler); DL(DestroySampler);
    DL(CreateShaderModule); DL(DestroyShaderModule); DL(CreateRenderPass); DL(DestroyRenderPass);
    DL(CreateFramebuffer); DL(DestroyFramebuffer);
    DL(CreateDescriptorSetLayout); DL(DestroyDescriptorSetLayout);
    DL(CreatePipelineLayout); DL(DestroyPipelineLayout);
    DL(CreateGraphicsPipelines); DL(DestroyPipeline);
    DL(CreateDescriptorPool); DL(DestroyDescriptorPool);
    DL(AllocateDescriptorSets); DL(UpdateDescriptorSets); DL(ResetDescriptorPool);
    DL(CreateCommandPool); DL(DestroyCommandPool); DL(AllocateCommandBuffers);
    DL(BeginCommandBuffer); DL(EndCommandBuffer); DL(ResetCommandBuffer);
    DL(CreateFence); DL(DestroyFence); DL(WaitForFences); DL(ResetFences);
    DL(QueueSubmit); DL(QueueWaitIdle);
    DL(CmdPipelineBarrier); DL(CmdCopyBufferToImage); DL(CmdCopyImageToBuffer);
    DL(CmdBeginRenderPass); DL(CmdEndRenderPass); DL(CmdBindPipeline);
    DL(CmdSetViewport); DL(CmdSetScissor); DL(CmdBindVertexBuffers);
    DL(CmdBindIndexBuffer); DL(CmdBindDescriptorSets); DL(CmdDrawIndexed);
#undef DL
    return true;
}

AsterStatus aster_gpu_vulkan_create(const AsterGpuConfig *cfg, AsterGpuDevice *out_dev)
{
    if (!out_dev) return ASTER_INVALID;
    memset(out_dev, 0, sizeof(*out_dev));

    VkGpuCtx *v = (VkGpuCtx *)calloc(1u, sizeof(*v));
    if (!v) return ASTER_NOMEM;

    static const char *const lib_names[] = {
#if defined(__APPLE__)
        "libvulkan.1.dylib", "libvulkan.dylib", "libMoltenVK.dylib"
#else
        "libvulkan.so.1", "libvulkan.so"
#endif
    };
    for (size_t i = 0u; i < sizeof(lib_names) / sizeof(lib_names[0]) && !v->lib; ++i) {
        v->lib = dlopen(lib_names[i], RTLD_LAZY | RTLD_LOCAL);
    }
    if (!v->lib) { free(v); return ASTER_UNSUPPORTED; }

    void *gipa = dlsym(v->lib, "vkGetInstanceProcAddr");
    if (!gipa) { vk_destroy(v); return ASTER_UNSUPPORTED; }
    memcpy(&v->vk.GetInstanceProcAddr, &gipa, sizeof(gipa));

    if (cfg && cfg->native_display) {
        v->instance = (VkInstance)cfg->native_display;
        v->own_instance = false;
    } else {
        PFN_vkVoidFunction ci = v->vk.GetInstanceProcAddr(NULL, "vkCreateInstance");
        if (!ci) { vk_destroy(v); return ASTER_UNSUPPORTED; }
        memcpy(&v->vk.CreateInstance, &ci, sizeof(ci));

        VkApplicationInfo ai;
        memset(&ai, 0, sizeof(ai));
        ai.sType = VK_STRUCTURE_TYPE_APPLICATION_INFO;
        ai.pApplicationName = "Aster"; ai.pEngineName = "AsterGPU";
        ai.apiVersion = VK_API_VERSION_1_1;

        VkInstanceCreateInfo ici;
        memset(&ici, 0, sizeof(ici));
        ici.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO;
        ici.pApplicationInfo = &ai;
        if (v->vk.CreateInstance(&ici, NULL, &v->instance) != VK_SUCCESS) {
            vk_destroy(v); return ASTER_UNSUPPORTED;
        }
        v->own_instance = true;
    }

    if (!load_vk_instance_procs(v)) { vk_destroy(v); return ASTER_UNSUPPORTED; }

    uint32_t ndevs = 0u;
    if (v->vk.EnumeratePhysicalDevices(v->instance, &ndevs, NULL) != VK_SUCCESS || ndevs == 0u) {
        vk_destroy(v); return ASTER_UNSUPPORTED;
    }
    VkPhysicalDevice devs[8];
    if (ndevs > 8u) ndevs = 8u;
    (void)v->vk.EnumeratePhysicalDevices(v->instance, &ndevs, devs);
    v->phys = devs[0];
    for (uint32_t i = 0u; i < ndevs; ++i) {
        VkPhysicalDeviceProperties p;
        v->vk.GetPhysicalDeviceProperties(devs[i], &p);
        if (p.deviceType == VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU ||
            p.deviceType == VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU) {
            v->phys = devs[i];
            break;
        }
    }

    VkPhysicalDeviceProperties props;
    v->vk.GetPhysicalDeviceProperties(v->phys, &props);
    snprintf(v->renderer_name, sizeof(v->renderer_name), "%s", props.deviceName);
    v->max_tex_size = props.limits.maxImageDimension2D ? props.limits.maxImageDimension2D : 4096u;
    v->vk.GetPhysicalDeviceMemoryProperties(v->phys, &v->mem_props);

    uint32_t qcnt = 0u;
    v->vk.GetPhysicalDeviceQueueFamilyProperties(v->phys, &qcnt, NULL);
    VkQueueFamilyProperties qprops[16];
    if (qcnt > 16u) qcnt = 16u;
    v->vk.GetPhysicalDeviceQueueFamilyProperties(v->phys, &qcnt, qprops);
    v->queue_family = UINT32_MAX;
    for (uint32_t i = 0u; i < qcnt; ++i) {
        if (qprops[i].queueFlags & VK_QUEUE_GRAPHICS_BIT) { v->queue_family = i; break; }
    }
    if (v->queue_family == UINT32_MAX) { vk_destroy(v); return ASTER_UNSUPPORTED; }

    if (cfg && cfg->native_device) {
        v->device = (VkDevice)cfg->native_device;
        v->own_device = false;
    } else {
        float prio = 1.0f;
        VkDeviceQueueCreateInfo qci = { VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO, NULL, 0u, v->queue_family, 1u, &prio };
        VkDeviceCreateInfo dci;
        memset(&dci, 0, sizeof(dci));
        dci.sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO;
        dci.queueCreateInfoCount = 1u; dci.pQueueCreateInfos = &qci;
        if (v->vk.CreateDevice(v->phys, &dci, NULL, &v->device) != VK_SUCCESS) {
            vk_destroy(v); return ASTER_IO;
        }
        v->own_device = true;
    }

    if (!load_vk_device_procs(v)) { vk_destroy(v); return ASTER_UNSUPPORTED; }
    v->vk.GetDeviceQueue(v->device, v->queue_family, 0u, &v->queue);

    /* Command pool, buffers, fence */
    VkCommandPoolCreateInfo cpci = { VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO, NULL, VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT, v->queue_family };
    if (v->vk.CreateCommandPool(v->device, &cpci, NULL, &v->cmd_pool) != VK_SUCCESS) { vk_destroy(v); return ASTER_IO; }
    VkCommandBuffer cbs[2];
    VkCommandBufferAllocateInfo cbai = { VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO, NULL, v->cmd_pool, VK_COMMAND_BUFFER_LEVEL_PRIMARY, 2u };
    if (v->vk.AllocateCommandBuffers(v->device, &cbai, cbs) != VK_SUCCESS) { vk_destroy(v); return ASTER_IO; }
    v->cmd_buf = cbs[0]; v->util_cmd = cbs[1];
    VkFenceCreateInfo fci = { VK_STRUCTURE_TYPE_FENCE_CREATE_INFO, NULL, 0u };
    if (v->vk.CreateFence(v->device, &fci, NULL, &v->fence) != VK_SUCCESS) { vk_destroy(v); return ASTER_IO; }

    /* Descriptor layout & pool */
    VkDescriptorSetLayoutBinding binds[4] = {
        { 0u, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 1u, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, NULL },
        { 1u, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1u, VK_SHADER_STAGE_FRAGMENT_BIT, NULL },
        { 2u, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1u, VK_SHADER_STAGE_FRAGMENT_BIT, NULL },
        { 3u, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1u, VK_SHADER_STAGE_FRAGMENT_BIT, NULL }
    };
    VkDescriptorSetLayoutCreateInfo dsl = { VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO, NULL, 0u, 4u, binds };
    if (v->vk.CreateDescriptorSetLayout(v->device, &dsl, NULL, &v->desc_layout) != VK_SUCCESS) { vk_destroy(v); return ASTER_IO; }

    VkDescriptorPoolSize psizes[2] = {
        { VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 2048u },
        { VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 6144u }
    };
    VkDescriptorPoolCreateInfo dpci = { VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO, NULL, VK_DESCRIPTOR_POOL_CREATE_FREE_DESCRIPTOR_SET_BIT, 2048u, 2u, psizes };
    if (v->vk.CreateDescriptorPool(v->device, &dpci, NULL, &v->desc_pool) != VK_SUCCESS) { vk_destroy(v); return ASTER_IO; }

    VkPipelineLayoutCreateInfo plci = { VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO, NULL, 0u, 1u, &v->desc_layout, 0u, NULL };
    if (v->vk.CreatePipelineLayout(v->device, &plci, NULL, &v->pipe_layout) != VK_SUCCESS) { vk_destroy(v); return ASTER_IO; }

    /* Render passes (clear & load) */
    for (int m = 0; m < 2; ++m) {
        VkAttachmentDescription ad;
        memset(&ad, 0, sizeof(ad));
        ad.format = VK_FORMAT_B8G8R8A8_UNORM;
        ad.samples = VK_SAMPLE_COUNT_1_BIT;
        ad.loadOp = (m == 0) ? VK_ATTACHMENT_LOAD_OP_CLEAR : VK_ATTACHMENT_LOAD_OP_LOAD;
        ad.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
        ad.stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
        ad.stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
        ad.initialLayout = (m == 0) ? VK_IMAGE_LAYOUT_UNDEFINED : VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        ad.finalLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        VkAttachmentReference ref = { 0u, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL };
        VkSubpassDescription sp;
        memset(&sp, 0, sizeof(sp));
        sp.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
        sp.colorAttachmentCount = 1u; sp.pColorAttachments = &ref;
        VkRenderPassCreateInfo rpci = { VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO, NULL, 0u, 1u, &ad, 1u, &sp, 0u, NULL };
        VkRenderPass *dst = (m == 0) ? &v->rp_clear : &v->rp_load;
        if (v->vk.CreateRenderPass(v->device, &rpci, NULL, dst) != VK_SUCCESS) { vk_destroy(v); return ASTER_IO; }
    }

    /* Samplers */
    VkSamplerCreateInfo sci;
    memset(&sci, 0, sizeof(sci));
    sci.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
    sci.magFilter = sci.minFilter = VK_FILTER_LINEAR;
    sci.addressModeU = sci.addressModeV = sci.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    (void)v->vk.CreateSampler(v->device, &sci, NULL, &v->smp_linear);
    sci.magFilter = sci.minFilter = VK_FILTER_NEAREST;
    (void)v->vk.CreateSampler(v->device, &sci, NULL, &v->smp_nearest);

    /* Shader modules (Vertex + 6 distinct Fragment SPIR-V 1.0 modules) */
    VkShaderModuleCreateInfo vs_ci = { VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO, NULL, 0u, sizeof(kAsterVkVertSpv), kAsterVkVertSpv };
    if (v->vk.CreateShaderModule(v->device, &vs_ci, NULL, &v->vs_mod) != VK_SUCCESS) { vk_destroy(v); return ASTER_IO; }
    static const struct { const uint32_t *code; size_t bytes; } kFsMods[ASTER_GPU_SHADER_COUNT] = {
        { kAsterVkFragSolidSdfSpv,  sizeof(kAsterVkFragSolidSdfSpv) },
        { kAsterVkFragPathSpv,      sizeof(kAsterVkFragPathSpv) },
        { kAsterVkFragTextureSpv,   sizeof(kAsterVkFragTextureSpv) },
        { kAsterVkFragBlurSpv,      sizeof(kAsterVkFragBlurSpv) },
        { kAsterVkFragBlendSpv,     sizeof(kAsterVkFragBlendSpv) },
        { kAsterVkFragYuvVideoSpv,  sizeof(kAsterVkFragYuvVideoSpv) }
    };
    for (int s = 0; s < ASTER_GPU_SHADER_COUNT; ++s) {
        VkShaderModuleCreateInfo fs_ci = { VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO, NULL, 0u, kFsMods[s].bytes, kFsMods[s].code };
        if (v->vk.CreateShaderModule(v->device, &fs_ci, NULL, &v->fs_mods[s]) != VK_SUCCESS) { vk_destroy(v); return ASTER_IO; }
    }

    /* Per-frame staging ring */
    if (!vk_create_buffer(v, VK_STAGING_CAP,
                          VK_BUFFER_USAGE_VERTEX_BUFFER_BIT | VK_BUFFER_USAGE_INDEX_BUFFER_BIT | VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT,
                          VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
                          &v->ring_buf, &v->ring_mem) ||
        v->vk.MapMemory(v->device, v->ring_mem, 0u, VK_STAGING_CAP, 0u, (void **)&v->ring_ptr) != VK_SUCCESS) {
        vk_destroy(v); return ASTER_NOMEM;
    }

    uint32_t white = 0xFFFFFFFFu;
    (void)vk_create_tex(v, 1u, 1u, ASTER_GPU_FMT_BGRA8_PREMUL, &white, 4u, &v->dummy_tex);

    out_dev->abi_version = ASTER_GPU_ABI_VERSION;
    out_dev->struct_size = sizeof(*out_dev);
    out_dev->kind = ASTER_GPU_VULKAN;
    out_dev->context = v;
    out_dev->get_caps = vk_get_caps;
    out_dev->destroy = vk_destroy;
    out_dev->create_texture = vk_create_tex;
    out_dev->update_texture = vk_update_tex;
    out_dev->import_external_texture = vk_import_ext_tex;
    out_dev->destroy_texture = vk_destroy_tex;
    out_dev->create_render_target = vk_create_rt;
    out_dev->destroy_render_target = vk_destroy_rt;
    out_dev->begin_frame = vk_begin_frame;
    out_dev->begin_pass = vk_begin_pass;
    out_dev->draw_mesh = vk_draw_mesh;
    out_dev->end_pass = vk_end_pass;
    out_dev->end_frame = vk_end_frame;
    out_dev->present = NULL;
    out_dev->readback = vk_readback;
    return ASTER_OK;
}
